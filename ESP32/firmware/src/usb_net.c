#include "usb_net.h"
#include "usb_mode_proto.h"
#include "wifi_services.h"

#include "tusb.h"
#include "device/usbd_pvt.h"

#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_defaults.h"
#include "dhcpserver/dhcpserver.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include <stdlib.h>
#include <string.h>

static const char *TAG = "usb_ncm";

#define NCM_TXQ_DEPTH 8u

typedef struct {
    uint16_t len;
    uint8_t data[];
} ncm_frame_t;

/* Host-side MAC (iMACAddress); TinyUSB's net_device.h declares it. */
uint8_t tud_network_mac_address[6];

static uint8_t s_dev_mac[6];
static esp_netif_t *s_netif;         /* published (release) once the netif is started */
static QueueHandle_t s_txq;
static ncm_frame_t *s_tx_hold;       /* TinyUSB task only: frame waiting for a free NTB */
static uint32_t s_tx_kick;
static uint32_t s_tusb_ready;
static uint32_t s_host_filter;
static uint32_t s_rx_frames;
static uint32_t s_tx_frames;
static uint32_t s_tx_drops;
static uint32_t s_leases;
static int s_drv_handle;             /* esp_netif needs a non-NULL io-driver handle */

int eczas_netif_stack_init(void)
{
    static int s_ready;
    esp_err_t err;

    if (__atomic_load_n(&s_ready, __ATOMIC_ACQUIRE))
        return 0;
    err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
        return -1;
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
        return -1;
    __atomic_store_n(&s_ready, 1, __ATOMIC_RELEASE);
    return 0;
}

void usb_net_prepare(uint8_t host_mac_out[6])
{
    if (esp_read_mac(s_dev_mac, ESP_MAC_ETH) != ESP_OK)
        (void)esp_efuse_mac_get_default(s_dev_mac);
    usb_net_host_mac(s_dev_mac, tud_network_mac_address);
    memcpy(host_mac_out, tud_network_mac_address, 6u);
}

/* ---------------------------------------------------------------- TX (lwIP -> USB) */

static void tx_flush(void)
{
    ncm_frame_t *f;

    free(s_tx_hold);
    s_tx_hold = NULL;
    while (s_txq != NULL && xQueueReceive(s_txq, &f, 0) == pdTRUE)
        free(f);
}

/* TinyUSB task only (usbd_defer_func / usb task loop). */
static void tx_drain(void *arg)
{
    (void)arg;
    __atomic_store_n(&s_tx_kick, 0u, __ATOMIC_RELEASE);
    if (s_txq == NULL)
        return;
    if (!tud_ready()) {
        tx_flush();
        return;
    }
    for (;;) {
        ncm_frame_t *f = s_tx_hold;

        if (f == NULL && xQueueReceive(s_txq, &f, 0) != pdTRUE)
            return;
        s_tx_hold = NULL;
        if (!tud_network_can_xmit(f->len)) {
            /* All NTBs in flight: retried after the next transfer event. */
            s_tx_hold = f;
            return;
        }
        tud_network_xmit(f, f->len);
        free(f);
        __atomic_fetch_add(&s_tx_frames, 1u, __ATOMIC_RELAXED);
    }
}

uint16_t tud_network_xmit_cb(uint8_t *dst, void *ref, uint16_t arg)
{
    const ncm_frame_t *f = (const ncm_frame_t *)ref;

    (void)arg;
    memcpy(dst, f->data, f->len);
    return f->len;
}

/* lwIP tcpip thread: copy the frame and hand it to the TinyUSB task. */
static esp_err_t ncm_transmit(void *h, void *buffer, size_t len)
{
    ncm_frame_t *f;

    (void)h;
    if (len == 0u || len > CFG_TUD_NET_MTU)
        return ESP_ERR_INVALID_SIZE;
    if (!__atomic_load_n(&s_tusb_ready, __ATOMIC_ACQUIRE) || !tud_ready())
        return ESP_OK; /* no host: drop silently like an unplugged cable */
    f = malloc(sizeof *f + len);
    if (f == NULL) {
        __atomic_fetch_add(&s_tx_drops, 1u, __ATOMIC_RELAXED);
        return ESP_ERR_NO_MEM;
    }
    f->len = (uint16_t)len;
    memcpy(f->data, buffer, len);
    if (xQueueSend(s_txq, &f, 0) != pdTRUE) {
        free(f);
        __atomic_fetch_add(&s_tx_drops, 1u, __ATOMIC_RELAXED);
        return ESP_ERR_NO_MEM;
    }
    if (__atomic_exchange_n(&s_tx_kick, 1u, __ATOMIC_ACQ_REL) == 0u)
        usbd_defer_func(tx_drain, NULL, false);
    return ESP_OK;
}

/* ---------------------------------------------------------------- RX (USB -> lwIP) */

static void ncm_free_rx(void *h, void *buffer)
{
    (void)h;
    free(buffer);
}

/* TinyUSB task. The datagram is copied, so the NTB is released right away. */
bool tud_network_recv_cb(const uint8_t *src, uint16_t size)
{
    esp_netif_t *nif = __atomic_load_n(&s_netif, __ATOMIC_ACQUIRE);

    if (nif != NULL && size > 0u && size <= CFG_TUD_NET_MTU) {
        void *buf = malloc(size);

        if (buf != NULL) {
            memcpy(buf, src, size);
            (void)esp_netif_receive(nif, buf, size, NULL);
            __atomic_fetch_add(&s_rx_frames, 1u, __ATOMIC_RELAXED);
        }
    }
    tud_network_recv_renew();
    return true;
}

void tud_network_set_packet_filter_cb(uint16_t packet_filter)
{
    __atomic_store_n(&s_host_filter, (uint32_t)packet_filter, __ATOMIC_RELEASE);
}

void tud_network_init_cb(void)
{
    tx_flush();
}

void tud_umount_cb(void)
{
    __atomic_store_n(&s_host_filter, 0u, __ATOMIC_RELEASE);
}

void usb_net_tusb_ready(void)
{
    __atomic_store_n(&s_tusb_ready, 1u, __ATOMIC_RELEASE);
}

void usb_net_tusb_poll(void)
{
    if (s_tx_hold != NULL || (s_txq != NULL && uxQueueMessagesWaiting(s_txq) != 0u))
        tx_drain(NULL);
}

/* ---------------------------------------------------------------- netif */

static void on_ip_assigned(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const ip_event_ap_staipassigned_t *ev = (const ip_event_ap_staipassigned_t *)data;

    (void)arg;
    (void)base;
    (void)id;
    if (ev == NULL || ev->esp_netif != __atomic_load_n(&s_netif, __ATOMIC_ACQUIRE))
        return;
    __atomic_fetch_add(&s_leases, 1u, __ATOMIC_RELAXED);
    ESP_LOGI(TAG, "DHCP lease %u.%u.%u.%u (no router, no DNS)",
             (unsigned)esp_ip4_addr1_16(&ev->ip), (unsigned)esp_ip4_addr2_16(&ev->ip),
             (unsigned)esp_ip4_addr3_16(&ev->ip), (unsigned)esp_ip4_addr4_16(&ev->ip));
}

int usb_net_start(void)
{
    esp_netif_ip_info_t ip;
    esp_netif_inherent_config_t base;
    esp_netif_driver_ifconfig_t drv;
    esp_netif_config_t cfg;
    dhcps_offer_t off = 0;
    dhcps_lease_t lease;
    esp_netif_t *nif;

    if (__atomic_load_n(&s_netif, __ATOMIC_ACQUIRE) != NULL)
        return 0;
    if (eczas_netif_stack_init() != 0)
        return -1;
    if (s_txq == NULL)
        s_txq = xQueueCreate(NCM_TXQ_DEPTH, sizeof(ncm_frame_t *));
    if (s_txq == NULL)
        return -1;

    memset(&ip, 0, sizeof ip);
    esp_netif_set_ip4_addr(&ip.ip, ECZAS_USB_NET_O1, ECZAS_USB_NET_O2, ECZAS_USB_NET_O3, ECZAS_USB_NET_DEV);
    esp_netif_set_ip4_addr(&ip.netmask, 255, 255, 255, 0);
    /* ip.gw stays 0.0.0.0: lwIP dhcps adds option 3 only for a non-zero gw. */

    memset(&base, 0, sizeof base);
    base.flags = (esp_netif_flags_t)(ESP_NETIF_DHCP_SERVER | ESP_NETIF_FLAG_AUTOUP);
    memcpy(base.mac, s_dev_mac, sizeof base.mac);
    base.ip_info = &ip;
    base.if_key = "USB_NCM";
    base.if_desc = "usb_ncm";
    base.route_prio = 5; /* below Wi-Fi STA (100) / AP (10) */

    memset(&drv, 0, sizeof drv);
    drv.handle = &s_drv_handle;
    drv.transmit = ncm_transmit;
    drv.driver_free_rx_buffer = ncm_free_rx;

    memset(&cfg, 0, sizeof cfg);
    cfg.base = &base;
    cfg.driver = &drv;
    cfg.stack = ESP_NETIF_NETSTACK_DEFAULT_ETH;

    nif = esp_netif_new(&cfg);
    if (nif == NULL) {
        ESP_LOGE(TAG, "esp_netif_new failed");
        return -1;
    }
    /* No default gateway and no DNS server for the computer: belt and braces
     * on top of gw=0 and CONFIG_LWIP_DHCPS_ADD_DNS=n. */
    (void)esp_netif_dhcps_option(nif, ESP_NETIF_OP_SET, ESP_NETIF_ROUTER_SOLICITATION_ADDRESS, &off, sizeof off);
    (void)esp_netif_dhcps_option(nif, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &off, sizeof off);
    memset(&lease, 0, sizeof lease);
    lease.enable = true;
    lease.start_ip.addr = ESP_IP4TOADDR(ECZAS_USB_NET_O1, ECZAS_USB_NET_O2, ECZAS_USB_NET_O3,
                                        ECZAS_USB_NET_POOL_FIRST);
    lease.end_ip.addr = ESP_IP4TOADDR(ECZAS_USB_NET_O1, ECZAS_USB_NET_O2, ECZAS_USB_NET_O3,
                                      ECZAS_USB_NET_POOL_LAST);
    if (esp_netif_dhcps_option(nif, ESP_NETIF_OP_SET, ESP_NETIF_REQUESTED_IP_ADDRESS, &lease, sizeof lease) != ESP_OK)
        ESP_LOGW(TAG, "DHCP lease range not accepted, using the default pool");
    (void)esp_event_handler_register(IP_EVENT, IP_EVENT_AP_STAIPASSIGNED, on_ip_assigned, NULL);

    esp_netif_action_start(nif, NULL, 0, NULL);
    __atomic_store_n(&s_netif, nif, __ATOMIC_RELEASE);
    wifi_services_acquire(WIFI_SVC_OWNER_USB);
    ESP_LOGI(TAG, "USB-NCM up: " ECZAS_USB_NET_IP_STR "/24, DHCP .%u-.%u, Wi-Fi untouched",
             (unsigned)ECZAS_USB_NET_POOL_FIRST, (unsigned)ECZAS_USB_NET_POOL_LAST);
    return 0;
}

bool usb_net_is_up(void)
{
    return __atomic_load_n(&s_netif, __ATOMIC_ACQUIRE) != NULL;
}

void usb_net_get_info(usb_net_info_t *out)
{
    if (out == NULL)
        return;
    memset(out, 0, sizeof *out);
    out->up = usb_net_is_up();
    out->rx_frames = __atomic_load_n(&s_rx_frames, __ATOMIC_RELAXED);
    out->host_link = out->up && tud_ready() &&
                     (__atomic_load_n(&s_host_filter, __ATOMIC_ACQUIRE) != 0u || out->rx_frames != 0u);
    out->tx_frames = __atomic_load_n(&s_tx_frames, __ATOMIC_RELAXED);
    out->tx_drops = __atomic_load_n(&s_tx_drops, __ATOMIC_RELAXED);
    out->leases = __atomic_load_n(&s_leases, __ATOMIC_RELAXED);
}
