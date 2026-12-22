#include "wifi_services.h"

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#if defined(ESP_PLATFORM) && defined(CONFIG_ESP_WIFI_ENABLED) && CONFIG_ESP_WIFI_ENABLED

#include "wifi_dashboard_html.h"
#include "wifi_server.h"
#include "usb_device.h"

#include "esp_err.h"
#include "esp_http_server.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "lwip/sockets.h"

#include <stdio.h>
#include <string.h>
#include <sys/time.h>

static const char *TAG = "eczas_srv";

static httpd_handle_t s_httpd;
static uint32_t s_owners;          /* WIFI_SVC_OWNER_* bits (app_task writes) */
static int s_ntp_active;
static int s_wav_active;
static int s_wav_fd = -1;
static uint32_t s_ntp_requests;

static esp_err_t http_root_handler(httpd_req_t *req)
{
    (void)httpd_resp_set_type(req, "text/html; charset=utf-8");
    (void)httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, ECZAS_DASHBOARD_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t http_status_handler(httpd_req_t *req)
{
    net_status_snapshot_t snap;
    char json[1280];
    int n;

    wifi_server_get_status_snapshot(&snap);
    n = net_proto_format_status_json(&snap, json, sizeof json);
    if (n <= 0)
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "JSON error");

    (void)httpd_resp_set_type(req, "application/json");
    (void)httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, n);
}

#ifndef BOARD_ATS_MINI_V4
static void wav_stream_task(void *arg)
{
    httpd_req_t *req = (httpd_req_t *)arg;
    pcm_ringbuf_t *rb = wifi_server_audio_ringbuf();
    uint8_t hdr[NET_PROTO_WAV_HEADER_LEN];
    int16_t pcm[256];
    int idle_ticks = 0;
    esp_err_t err;

    net_proto_build_wav_header(hdr, NET_PROTO_WAV_DEFAULT_RATE);
    pcm_ringbuf_reset(rb);

    (void)httpd_resp_set_type(req, "audio/wav");
    (void)httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    err = httpd_resp_send_chunk(req, (const char *)hdr, (ssize_t)sizeof hdr);

    while (err == ESP_OK && wifi_services_active()) {
        size_t got = pcm_ringbuf_pop(rb, pcm, 256u);

        if (got > 0u) {
            idle_ticks = 0;
            err = httpd_resp_send_chunk(req, (const char *)pcm,
                                        (ssize_t)(got * sizeof(int16_t)));
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));
            idle_ticks++;
            if (idle_ticks >= 2) {
                /* Keep browser/phone audio player alive with silence in TIME mode. */
                idle_ticks = 0;
                memset(pcm, 0, 160u * sizeof(int16_t));
                err = httpd_resp_send_chunk(req, (const char *)pcm,
                                            (ssize_t)(160u * sizeof(int16_t)));
            }
        }
    }

    if (err == ESP_OK)
        (void)httpd_resp_send_chunk(req, NULL, 0);

    (void)httpd_req_async_handler_complete(req);
    __atomic_store_n(&s_wav_fd, -1, __ATOMIC_RELEASE);
    __atomic_store_n(&s_wav_active, 0, __ATOMIC_RELEASE);
    vTaskDelete(NULL);
}
#endif

static esp_err_t http_radio_wav_handler(httpd_req_t *req)
{
#ifdef BOARD_ATS_MINI_V4
    /* H5: On ATS-Mini V4, ADC2 (IO11) is paused while Wi-Fi is active; return honest 503. */
    static const char k_unavail[] =
        "Strumień /radio.wav nie jest dostępny na ATS-Mini V4 (ADC2/IO11 należy do odbiornika czasu "
        "i jest wstrzymywane przy Wi-Fi). Słuchaj radia z głośnika albo w Web Monitorze "
        "(tryb USB Monitor, strumień AUD).\n";
    (void)httpd_resp_set_status(req, "503 Service Unavailable");
    (void)httpd_resp_set_type(req, "text/plain; charset=utf-8");
    (void)httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, k_unavail, HTTPD_RESP_USE_STRLEN);
#else
    httpd_req_t *async_req = NULL;

    if (__atomic_exchange_n(&s_wav_active, 1, __ATOMIC_ACQ_REL) != 0)
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Audio stream busy");

    if (httpd_req_async_handler_begin(req, &async_req) != ESP_OK || !async_req) {
        __atomic_store_n(&s_wav_active, 0, __ATOMIC_RELEASE);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Async begin failed");
    }

    __atomic_store_n(&s_wav_fd, httpd_req_to_sockfd(async_req), __ATOMIC_RELEASE);

    if (xTaskCreatePinnedToCore(wav_stream_task, "wav_srv", 4096,
                                async_req, 4, NULL, 0) != pdPASS) {
        __atomic_store_n(&s_wav_fd, -1, __ATOMIC_RELEASE);
        (void)httpd_req_async_handler_complete(async_req);
        __atomic_store_n(&s_wav_active, 0, __ATOMIC_RELEASE);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Task create failed");
    }
    return ESP_OK;
#endif
}

static void ntp_server_task(void *arg)
{
    int sock;
    struct sockaddr_in bind_addr;
    struct timeval tv;
    int reuse = 1;

    (void)arg;
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "NTP socket create failed");
        __atomic_store_n(&s_ntp_active, 0, __ATOMIC_RELEASE);
        vTaskDelete(NULL);
        return;
    }

    (void)setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
    tv.tv_sec = 0;
    tv.tv_usec = 250000;
    (void)setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);

    memset(&bind_addr, 0, sizeof bind_addr);
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons(123);
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(sock, (struct sockaddr *)&bind_addr, sizeof bind_addr) < 0) {
        ESP_LOGE(TAG, "NTP bind UDP:123 failed");
        close(sock);
        __atomic_store_n(&s_ntp_active, 0, __ATOMIC_RELEASE);
        vTaskDelete(NULL);
        return;
    }

    while (wifi_services_active()) {
        uint8_t req[64];
        uint8_t resp[NET_PROTO_NTP_PACKET_LEN];
        struct sockaddr_in peer;
        socklen_t peer_len = sizeof peer;
        int n = recvfrom(sock, req, sizeof req, 0,
                         (struct sockaddr *)&peer, &peer_len);

        if (n >= (int)NET_PROTO_NTP_PACKET_LEN) {
            net_ntp_clock_t clk;
            net_ntp_clock_t xmit;
            int out_len;

            wifi_server_get_ntp_clock(&clk);
            wifi_server_get_ntp_clock(&xmit);
            clk.xmit_unix_sec = xmit.unix_sec;
            clk.xmit_unix_usec = xmit.unix_usec;
            out_len = net_proto_build_ntp_reply(req, (size_t)n, &clk, resp);
            if (out_len == (int)NET_PROTO_NTP_PACKET_LEN) {
                (void)sendto(sock, resp, (size_t)out_len, 0,
                             (struct sockaddr *)&peer, peer_len);
                __atomic_fetch_add(&s_ntp_requests, 1u, __ATOMIC_RELAXED);
            }
        }
    }

    close(sock);
    __atomic_store_n(&s_ntp_active, 0, __ATOMIC_RELEASE);
    vTaskDelete(NULL);
}

/* Reboot delay after an HTTP USB-mode request: the JSON answer must leave the
 * USB-NCM / Wi-Fi link before the device re-enumerates. */
#define USB_HTTP_REBOOT_DELAY_MS 800u

static esp_err_t send_json(httpd_req_t *req, const char *status, const char *json)
{
    if (status != NULL)
        (void)httpd_resp_set_status(req, status);
    (void)httpd_resp_set_type(req, "application/json");
    (void)httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t http_usb_get_handler(httpd_req_t *req)
{
    const eczas_usb_mode_info_t *mi = usb_dev_info();
    uint8_t mask = usb_dev_custom_mask();
    char funcs[24];
    char json[320];

    (void)usb_custom_format(funcs, sizeof funcs, mask);
    snprintf(json, sizeof json,
             "{\"usb_mode\":\"%s\",\"pid\":\"0x%04X\",\"profile\":\"%s\",\"usb_ip\":\"%s\","
             "\"ncm\":%s,\"uac\":%s,\"nmea\":%s,\"custom_mask\":%u,\"custom\":\"%s\","
             "\"modes\":[\"monitor\",\"ntp\",\"custom\",\"boot\"]}",
             mi->token, (unsigned)mi->pid, mi->profile, mi->has_ncm ? ECZAS_USB_NET_IP_STR : "",
             mi->has_ncm ? "true" : "false", mi->has_uac ? "true" : "false",
             mi->cdc_is_nmea ? "true" : "false", (unsigned)mask, funcs);
    return send_json(req, NULL, json);
}

/* POST /api/usb?mode=monitor|ntp|custom|boot[&mask=ntp,audio|1|3|4|5|6] — switch
 * the Plug-and-Play USB mode (persisted in NVS), set the Własny functions
 * (mask alone implies mode=custom) or reboot into the ROM bootloader. POST
 * only, so a browser prefetch / crawler can never reboot the radio. */
static esp_err_t http_usb_post_handler(httpd_req_t *req)
{
    char query[96];
    char word[24];
    char mask_txt[40];
    char json[240];
    eczas_usb_mode_t m = USB_MODE_DEFAULT;
    usb_cmd_kind_t kind = USB_CMD_BAD_MODE;
    uint8_t mask = usb_dev_custom_mask();
    bool has_query = httpd_req_get_url_query_str(req, query, sizeof query) == ESP_OK;
    bool has_mask = has_query && httpd_query_key_value(query, "mask", mask_txt, sizeof mask_txt) == ESP_OK;

    if (has_query && httpd_query_key_value(query, "mode", word, sizeof word) == ESP_OK)
        kind = usb_mode_parse_target(word, &m);
    else if (has_mask) {
        kind = USB_CMD_SET_MODE;
        m = USB_MODE_CUSTOM;
    }
    if (kind == USB_CMD_BOOTLOADER) {
        usb_dev_request_bootloader(USB_HTTP_REBOOT_DELAY_MS);
        return send_json(req, NULL,
                         "{\"ok\":true,\"action\":\"bootloader\",\"rebooting\":true,\"usb\":\"303A:1001\"}");
    }
    if (kind != USB_CMD_SET_MODE)
        return send_json(req, "400 Bad Request",
                         "{\"ok\":false,\"error\":\"mode must be monitor, ntp, custom or boot\"}");
    if (has_mask) {
        for (char *p = mask_txt; *p != '\0'; ++p) {
            if (*p == '+')
                *p = ',';
        }
        if (!usb_custom_parse_list(mask_txt, &mask))
            return send_json(req, "400 Bad Request",
                             "{\"ok\":false,\"error\":\"mask: ntp|nmea [+audio] (1, 3, 4, 5, 6); audio needs ntp or nmea, ntp+audio+nmea needs 5 IN endpoints\"}");
    }
    if (m == usb_dev_mode() && mask == usb_dev_custom_mask()) {
        snprintf(json, sizeof json, "{\"ok\":true,\"usb_mode\":\"%s\",\"custom_mask\":%u,\"rebooting\":false}",
                 usb_mode_token(m), (unsigned)mask);
        return send_json(req, NULL, json);
    }
    if (usb_dev_request_config(m, mask, USB_HTTP_REBOOT_DELAY_MS) != 0)
        return send_json(req, "500 Internal Server Error", "{\"ok\":false,\"error\":\"nvs_write\"}");
    snprintf(json, sizeof json,
             "{\"ok\":true,\"usb_mode\":\"%s\",\"pid\":\"0x%04X\",\"profile\":\"%s\",\"custom_mask\":%u,"
             "\"rebooting\":true}",
             usb_mode_token(m), (unsigned)usb_mode_pid(m), usb_mode_resolve(m, mask)->profile, (unsigned)mask);
    return send_json(req, NULL, json);
}

/* POST /api/radio?mode=eczas|am — receiver mode (PCSK-225 224 kHz USB or
 * Polskie Radio Jedynka 225 kHz AM) without a serial CLI. */
static esp_err_t http_radio_post_handler(httpd_req_t *req)
{
    char query[32];
    char val[12];
    int r = -1;

    if (httpd_req_get_url_query_str(req, query, sizeof query) == ESP_OK &&
        httpd_query_key_value(query, "mode", val, sizeof val) == ESP_OK) {
        if (strcmp(val, "eczas") == 0 || strcmp(val, "pcsk") == 0 || strcmp(val, "time") == 0)
            r = WIFI_RADIO_REQ_ECZAS;
        else if (strcmp(val, "am") == 0 || strcmp(val, "radio") == 0 || strcmp(val, "jedynka") == 0)
            r = WIFI_RADIO_REQ_AM;
    }
    if (r < 0)
        return send_json(req, "400 Bad Request", "{\"ok\":false,\"error\":\"mode must be eczas or am\"}");
    wifi_server_request_radio(r);
    return send_json(req, NULL, r == WIFI_RADIO_REQ_AM ? "{\"ok\":true,\"radio\":\"am\"}"
                                                       : "{\"ok\":true,\"radio\":\"eczas\"}");
}

/* POST /api/wifi?on=1|0 — Wi-Fi radio on/off without a serial CLI (Zegar NTP).
 * HTTP/NTP keep running on USB-NCM either way. */
static esp_err_t http_wifi_post_handler(httpd_req_t *req)
{
    char query[32];
    char val[8];

    if (httpd_req_get_url_query_str(req, query, sizeof query) != ESP_OK ||
        httpd_query_key_value(query, "on", val, sizeof val) != ESP_OK ||
        (strcmp(val, "0") != 0 && strcmp(val, "1") != 0))
        return send_json(req, "400 Bad Request", "{\"ok\":false,\"error\":\"on must be 0 or 1\"}");
    wifi_server_request_power(val[0] == '1');
    return send_json(req, NULL, val[0] == '1' ? "{\"ok\":true,\"wifi\":\"on\"}" : "{\"ok\":true,\"wifi\":\"off\"}");
}

static void wifi_services_start(void)
{
    static const httpd_uri_t uri_usb_get = {
        .uri = "/api/usb", .method = HTTP_GET, .handler = http_usb_get_handler, .user_ctx = NULL
    };
    static const httpd_uri_t uri_usb_post = {
        .uri = "/api/usb", .method = HTTP_POST, .handler = http_usb_post_handler, .user_ctx = NULL
    };
    static const httpd_uri_t uri_wifi_post = {
        .uri = "/api/wifi", .method = HTTP_POST, .handler = http_wifi_post_handler, .user_ctx = NULL
    };
    static const httpd_uri_t uri_radio_post = {
        .uri = "/api/radio", .method = HTTP_POST, .handler = http_radio_post_handler, .user_ctx = NULL
    };
    static const httpd_uri_t uri_root = {
        .uri = "/", .method = HTTP_GET, .handler = http_root_handler, .user_ctx = NULL
    };
    static const httpd_uri_t uri_status = {
        .uri = "/api/status", .method = HTTP_GET, .handler = http_status_handler, .user_ctx = NULL
    };
    static const httpd_uri_t uri_wav = {
        .uri = "/radio.wav", .method = HTTP_GET, .handler = http_radio_wav_handler, .user_ctx = NULL
    };

    if (!s_httpd) {
        httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
        cfg.core_id = 0;
        cfg.task_priority = 5;
        cfg.stack_size = 6144;
        cfg.max_open_sockets = 4;
        cfg.lru_purge_enable = true;

        if (httpd_start(&s_httpd, &cfg) == ESP_OK) {
            (void)httpd_register_uri_handler(s_httpd, &uri_root);
            (void)httpd_register_uri_handler(s_httpd, &uri_status);
            (void)httpd_register_uri_handler(s_httpd, &uri_wav);
            (void)httpd_register_uri_handler(s_httpd, &uri_usb_get);
            (void)httpd_register_uri_handler(s_httpd, &uri_usb_post);
            (void)httpd_register_uri_handler(s_httpd, &uri_wifi_post);
            (void)httpd_register_uri_handler(s_httpd, &uri_radio_post);
        } else {
            ESP_LOGE(TAG, "httpd_start failed");
            s_httpd = NULL;
        }
    }

    if (__atomic_exchange_n(&s_ntp_active, 1, __ATOMIC_ACQ_REL) == 0) {
        if (xTaskCreatePinnedToCore(ntp_server_task, "ntp_srv", 4096,
                                    NULL, 6, NULL, 0) != pdPASS) {
            __atomic_store_n(&s_ntp_active, 0, __ATOMIC_RELEASE);
            ESP_LOGE(TAG, "NTP task create failed");
        }
    }
}

static void wifi_services_stop(void)
{
    int wait_ms;
    int fd = __atomic_load_n(&s_wav_fd, __ATOMIC_ACQUIRE);

    /* M8: Force-unblock any active /radio.wav client socket BEFORE waiting and httpd_stop() */
    if (fd >= 0) {
        if (s_httpd)
            (void)httpd_sess_trigger_close(s_httpd, fd);
        (void)shutdown(fd, SHUT_RDWR);
    }

    for (wait_ms = 0; wait_ms < 1000; wait_ms += 20) {
        if (!__atomic_load_n(&s_wav_active, __ATOMIC_ACQUIRE) &&
            !__atomic_load_n(&s_ntp_active, __ATOMIC_ACQUIRE))
            break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (s_httpd) {
        (void)httpd_stop(s_httpd);
        s_httpd = NULL;
    }
}

void wifi_services_acquire(unsigned owner)
{
    (void)__atomic_fetch_or(&s_owners, (uint32_t)owner, __ATOMIC_ACQ_REL);
    /* Idempotent for an already running httpd / NTP task. */
    wifi_services_start();
}

void wifi_services_release(unsigned owner)
{
    uint32_t left = __atomic_and_fetch(&s_owners, ~(uint32_t)owner, __ATOMIC_ACQ_REL);

    if (left == 0u)
        wifi_services_stop();
}

int wifi_services_active(void)
{
    return __atomic_load_n(&s_owners, __ATOMIC_ACQUIRE) != 0u ? 1 : 0;
}

int wifi_services_ntp_active(void)
{
    return __atomic_load_n(&s_ntp_active, __ATOMIC_ACQUIRE) ? 1 : 0;
}

uint32_t wifi_services_ntp_requests(void)
{
    return __atomic_load_n(&s_ntp_requests, __ATOMIC_RELAXED);
}

#else

void wifi_services_acquire(unsigned owner) { (void)owner; }
void wifi_services_release(unsigned owner) { (void)owner; }
int wifi_services_active(void) { return 0; }
int wifi_services_ntp_active(void) { return 0; }
uint32_t wifi_services_ntp_requests(void) { return 0u; }

#endif
