#include "net_proto.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *msg)
{
    fprintf(stderr, "FAIL: %s\n", msg);
    return 1;
}

static uint32_t get_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

static uint16_t get_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int test_ntp_stratum1_and_leap(void)
{
    uint8_t req[NET_PROTO_NTP_PACKET_LEN];
    uint8_t resp[NET_PROTO_NTP_PACKET_LEN];
    net_ntp_clock_t clk;
    int rc;

    memset(req, 0, sizeof req);
    req[0] = (0u << 6) | (4u << 3) | 3u; /* VN=4, Mode=3 (Client) */
    req[2] = 6u;                         /* Poll=6 */
    /* Client Transmit Timestamp (bytes 40..47) */
    req[40] = 0xEAu;
    req[41] = 0x12u;
    req[42] = 0x34u;
    req[43] = 0x56u;
    req[44] = 0x78u;
    req[45] = 0x9Au;
    req[46] = 0xBCu;
    req[47] = 0xDEu;

    memset(&clk, 0, sizeof clk);
    clk.unix_sec = 1796131200LL; /* 2026-12-01T13:20:00Z */
    clk.unix_usec = 500000u;     /* exactly 0.5 s -> 0x80000000 */
    clk.has_fix = 1;
    clk.leap_ind = 0u;
    clk.ref_unix_sec = 1796131197LL;

    rc = net_proto_build_ntp_reply(req, sizeof req, &clk, resp);
    if (rc != 48)
        return fail("NTP Stratum-1 reply must return 48");

    /* LI=0, VN=4, Mode=4 -> 0x24 */
    if (resp[0] != 0x24u)
        return fail("NTP header byte 0 mismatch for LI=0 VN=4 Mode=4");
    if (resp[1] != 1u)
        return fail("NTP Stratum must be 1 when FIX=1");
    if (resp[2] != 6u)
        return fail("NTP Poll must echo client poll");
    if ((int8_t)resp[3] != -10)
        return fail("NTP Precision must be -10");
    if (get_be32(resp + 4u) != 0u)
        return fail("NTP Root Delay must be 0");
    /* H5: 3 s holdover age -> 328 + round(3 * 20e-6 * 65536) = 332 */
    if (get_be32(resp + 8u) != 332u)
        return fail("NTP Root Dispersion mismatch for 3s holdover");
    if (memcmp(resp + 12u, "ECZ\0", 4u) != 0)
        return fail("NTP Reference ID must be 'ECZ\\0'");

    /* Reference timestamp: 1796131197 + 2208988800 */
    if (get_be32(resp + 16u) != (uint32_t)(1796131197ULL + NET_PROTO_NTP_UNIX_OFFSET) ||
        get_be32(resp + 20u) != 0u)
        return fail("NTP Reference Timestamp mismatch");

    /* Originate timestamp must copy req[40..47] verbatim */
    if (memcmp(resp + 24u, req + 40u, 8u) != 0)
        return fail("NTP Originate Timestamp did not copy client Transmit Timestamp");

    /* Receive & Transmit timestamps: sec + 0.5s (0x80000000).
     * Unset T3 copies T2 so a single clock sample still fills both stamps. */
    {
        uint32_t exp_sec = (uint32_t)(1796131200ULL + NET_PROTO_NTP_UNIX_OFFSET);
        if (get_be32(resp + 32u) != exp_sec || get_be32(resp + 36u) != 0x80000000u)
            return fail("NTP Receive Timestamp mismatch");
        if (get_be32(resp + 40u) != exp_sec || get_be32(resp + 44u) != 0x80000000u)
            return fail("NTP Transmit Timestamp mismatch");
    }

    /* Leap second indicators: LI=1 (+1s) and LI=2 (-1s) */
    clk.leap_ind = 1u;
    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48 ||
        (resp[0] >> 6) != 1u)
        return fail("NTP LI=1 (+1s leap) mismatch");

    clk.leap_ind = 2u;
    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48 ||
        (resp[0] >> 6) != 2u)
        return fail("NTP LI=2 (-1s leap) mismatch");

    /* Symmetric active client (mode 1) with VN=3 must also succeed */
    req[0] = (0u << 6) | (3u << 3) | 1u;
    clk.leap_ind = 0u;
    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48 ||
        resp[0] != 0x24u)
        return fail("NTP mode=1 VN=3 client should be accepted");

    /* H5: Holdover dispersion growth (5 ms + 20 ppm * age_s) & expiry (>3600 s -> Stratum 16) */
    clk.leap_ind = 0u;
    clk.holdover_age_s = 0u;
    clk.ref_unix_sec = clk.unix_sec;
    req[0] = (0u << 6) | (4u << 3) | 3u;
    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48 ||
        resp[1] != 1u || get_be32(resp + 8u) != 328u)
        return fail("NTP 0s holdover must yield base 328 (5 ms) dispersion");

    clk.holdover_age_s = 1000u; /* +20 ms -> +1311 in 16.16 s => 1639 */
    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48 ||
        resp[1] != 1u || get_be32(resp + 8u) != 1639u || !net_proto_ntp_is_synced(&clk))
        return fail("NTP 1000s holdover dispersion mismatch");

    clk.holdover_age_s = 3600u; /* +72 ms -> +4719 in 16.16 s => 5047 */
    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48 ||
        resp[1] != 1u || get_be32(resp + 8u) != 5047u || !net_proto_ntp_is_synced(&clk))
        return fail("NTP 3600s boundary holdover should still be Stratum 1");

    clk.holdover_age_s = 3601u; /* > 1 hour -> MUST drop to unsync Stratum 16 / LI=3 */
    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48 ||
        (resp[0] >> 6) != 3u || resp[1] != 16u ||
        memcmp(resp + 12u, "INIT", 4u) != 0 ||
        get_be32(resp + 8u) != 0x00010000u ||
        net_proto_ntp_is_synced(&clk))
        return fail("NTP >3600s holdover must drop to unsync Stratum 16 / LI=3");

    return 0;
}

static uint32_t ntp_frac_from_usec(uint32_t unix_usec)
{
    return (uint32_t)(((uint64_t)unix_usec << 32) / 1000000ULL);
}

static int test_ntp_recv_xmit_and_extrapolate(void)
{
    uint8_t req[NET_PROTO_NTP_PACKET_LEN];
    uint8_t resp[NET_PROTO_NTP_PACKET_LEN];
    net_ntp_clock_t clk;
    int64_t snap_posix;
    int64_t snap_local;
    int64_t later;
    int64_t slope_posix;
    uint32_t exp_sec;

    memset(req, 0, sizeof req);
    req[0] = (0u << 6) | (4u << 3) | 3u;
    req[40] = 0x11u;
    req[47] = 0x22u;

    memset(&clk, 0, sizeof clk);
    clk.unix_sec = 1796131200LL;
    clk.unix_usec = 500000u;
    clk.has_fix = 1;
    clk.ref_unix_sec = 1796131200LL;
    clk.xmit_unix_sec = 1796131200LL;
    clk.xmit_unix_usec = 501000u;

    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48)
        return fail("NTP reply with distinct T2/T3 failed");
    if (memcmp(resp + 24u, req + 40u, 8u) != 0)
        return fail("NTP Originate Timestamp must still copy client Transmit Timestamp");

    exp_sec = (uint32_t)(1796131200ULL + NET_PROTO_NTP_UNIX_OFFSET);
    if (get_be32(resp + 32u) != exp_sec ||
        get_be32(resp + 36u) != ntp_frac_from_usec(500000u))
        return fail("NTP T2 Receive Timestamp mismatch");
    if (get_be32(resp + 40u) != exp_sec ||
        get_be32(resp + 44u) != ntp_frac_from_usec(501000u))
        return fail("NTP T3 Transmit Timestamp mismatch");
    if (memcmp(resp + 32u, resp + 40u, 8u) == 0)
        return fail("NTP T2 and T3 must differ when the clock advanced");

    snap_posix = 1796131200LL * 1000000LL + 500000LL;
    snap_local = 1000000LL;
    later = net_proto_ntp_extrapolate_posix_us(snap_posix, snap_local,
                                               snap_local + 15000000LL, 1.0);
    if (later != snap_posix + 15000000LL)
        return fail("NTP extrapolation beyond 10 s must not freeze");
    if (later == snap_posix)
        return fail("NTP extrapolation froze at the snapshot");

    slope_posix = net_proto_ntp_extrapolate_posix_us(snap_posix, snap_local,
                                                     snap_local + 1000000LL,
                                                     1.000020);
    if (slope_posix != snap_posix + 1000020LL)
        return fail("NTP slope != 1 must change extrapolated POSIX time");
    if (slope_posix == snap_posix + 1000000LL)
        return fail("NTP slope 1.000020 must not match 1:1 extrapolation");

    if (net_proto_ntp_extrapolate_posix_us(snap_posix, snap_local,
                                           snap_local + 1000000LL, 0.0) !=
        snap_posix + 1000000LL)
        return fail("NTP unknown slope must default to 1.0");

    return 0;
}

static int test_ntp_unsync_and_malformed(void)
{
    uint8_t req[NET_PROTO_NTP_PACKET_LEN];
    uint8_t resp[NET_PROTO_NTP_PACKET_LEN];
    net_ntp_clock_t clk;

    memset(req, 0, sizeof req);
    req[0] = (0u << 6) | (4u << 3) | 3u;
    memset(&clk, 0, sizeof clk);
    clk.has_fix = 0;

    if (net_proto_build_ntp_reply(req, sizeof req, &clk, resp) != 48)
        return fail("NTP unsync reply failed");
    if ((resp[0] >> 6) != 3u)
        return fail("NTP unsync must set LI=3");
    if (resp[1] != 16u)
        return fail("NTP unsync must set Stratum=16");
    if (memcmp(resp + 12u, "INIT", 4u) != 0)
        return fail("NTP unsync Reference ID must be 'INIT'");

    /* Malformed / short / wrong-mode packets */
    if (net_proto_build_ntp_reply(req, 47u, &clk, resp) != -1)
        return fail("NTP must reject 47-byte short packet");
    if (net_proto_build_ntp_reply(NULL, 48u, &clk, resp) != -1)
        return fail("NTP must reject NULL request");

    req[0] = (0u << 6) | (4u << 3) | 4u; /* Mode=4 (Server) -> reject */
    if (net_proto_build_ntp_reply(req, 48u, &clk, resp) != -1)
        return fail("NTP must reject server-mode packet");

    req[0] = (0u << 6) | (0u << 3) | 3u; /* VN=0 -> reject */
    if (net_proto_build_ntp_reply(req, 48u, &clk, resp) != -1)
        return fail("NTP must reject VN=0 packet");

    return 0;
}

static int test_wav_streaming_header(void)
{
    uint8_t hdr[NET_PROTO_WAV_HEADER_LEN];

    net_proto_build_wav_header(hdr, 8000u);
    if (memcmp(hdr + 0u, "RIFF", 4u) != 0)
        return fail("WAV header missing RIFF");
    if (get_le32(hdr + 4u) != 36u + NET_PROTO_WAV_DATA_SIZE)
        return fail("WAV RIFF ChunkSize mismatch");
    if (memcmp(hdr + 8u, "WAVEfmt ", 8u) != 0)
        return fail("WAV header missing WAVEfmt ");
    if (get_le32(hdr + 16u) != 16u)
        return fail("WAV fmt Subchunk1Size must be 16");
    if (get_le16(hdr + 20u) != 1u)
        return fail("WAV AudioFormat must be 1 (PCM)");
    if (get_le16(hdr + 22u) != 1u)
        return fail("WAV NumChannels must be 1");
    if (get_le32(hdr + 24u) != 8000u)
        return fail("WAV SampleRate must be 8000");
    if (get_le32(hdr + 28u) != 16000u)
        return fail("WAV ByteRate must be 16000");
    if (get_le16(hdr + 32u) != 2u)
        return fail("WAV BlockAlign must be 2");
    if (get_le16(hdr + 34u) != 16u)
        return fail("WAV BitsPerSample must be 16");
    if (memcmp(hdr + 36u, "data", 4u) != 0)
        return fail("WAV header missing data chunk");
    if (get_le32(hdr + 40u) != NET_PROTO_WAV_DATA_SIZE)
        return fail("WAV streaming Subchunk2Size must be 0x7FFFF000");

    return 0;
}

static int test_pcm_ringbuf(void)
{
    pcm_ringbuf_t rb;
    int16_t out[512];
    uint32_t i;
    size_t popped;

    pcm_ringbuf_init(&rb);
    if (pcm_ringbuf_available(&rb) != 0u || pcm_ringbuf_drops(&rb) != 0u)
        return fail("fresh ringbuf must be empty with 0 drops");

    /* Fill to full capacity (4096) and verify overflow counts drops safely */
    for (i = 0u; i < PCM_RINGBUF_CAP; i++) {
        if (!pcm_ringbuf_push(&rb, (int16_t)(i - 2048u)))
            return fail("ringbuf push failed before capacity");
    }
    if (pcm_ringbuf_available(&rb) != PCM_RINGBUF_CAP)
        return fail("ringbuf available mismatch at full capacity");
    if (pcm_ringbuf_push(&rb, 12345) != 0)
        return fail("ringbuf push must fail when full");
    if (pcm_ringbuf_drops(&rb) != 1u)
        return fail("ringbuf drop counter must increment on overflow");

    /* Pop half, push across wrap-around boundary, verify sample integrity */
    popped = pcm_ringbuf_pop(&rb, out, 512u);
    if (popped != 512u)
        return fail("ringbuf pop count mismatch");
    for (i = 0u; i < 512u; i++) {
        if (out[i] != (int16_t)(i - 2048u))
            return fail("ringbuf first batch sample mismatch");
    }

    for (i = 0u; i < 300u; i++) {
        if (!pcm_ringbuf_push(&rb, (int16_t)(10000 + (int)i)))
            return fail("ringbuf wrap-around push failed");
    }
    /* Drain the remaining 3584 old samples + 300 wrapped samples */
    {
        uint32_t total = 0u;
        int16_t tmp[4096];

        while (total < 3884u) {
            size_t got = pcm_ringbuf_pop(&rb, tmp + total, 257u);
            if (got == 0u)
                return fail("ringbuf stalled before draining");
            total += (uint32_t)got;
        }
        if (total != 3884u || pcm_ringbuf_available(&rb) != 0u)
            return fail("ringbuf total drained mismatch");
        if (tmp[0] != (int16_t)(512 - 2048) ||
            tmp[3583] != (int16_t)(4095 - 2048) ||
            tmp[3584] != 10000 ||
            tmp[3883] != 10299)
            return fail("ringbuf wrap-around data corruption");
    }

    /* Reset discards unread samples cleanly */
    (void)pcm_ringbuf_push(&rb, 42);
    pcm_ringbuf_reset(&rb);
    if (pcm_ringbuf_available(&rb) != 0u)
        return fail("ringbuf reset did not clear available samples");

    return 0;
}

static int test_status_json_and_wifi_cli(void)
{
    net_status_snapshot_t st;
    char json[1280];
    char small[32];
    int n;

    memset(&st, 0, sizeof st);
    snprintf(st.time_utc, sizeof st.time_utc, "2026-12-01T13:20:00Z");
    st.fix = 1;
    st.dcd = 1;
    st.frm = 1;
    st.cnr_db = 24.5f;
    st.phase_rms_deg = 5.4f;
    st.f_if_hz = 988.70f;
    st.rx_mode_radio = 1;
    st.audio_pin = 1;
    st.audio_usb = 0;
    st.dnr = 0;
    st.ntp_stratum = 1;
    st.wifi_rssi = -52;
    snprintf(st.ip, sizeof st.ip, "192.168.1.42");
    snprintf(st.wifi_state, sizeof st.wifi_state, "connected");
    st.wifi_tx_dbm = 11;
    snprintf(st.ssid, sizeof st.ssid, "Dom\"WiFi\\1");

    n = net_proto_format_status_json(&st, json, sizeof json);
    if (n <= 0)
        return fail("JSON formatter returned error");
    if (!strstr(json, "\"time_utc\":\"2026-12-01T13:20:00Z\"") ||
        !strstr(json, "\"fix\":true") ||
        !strstr(json, "\"dcd\":true") ||
        !strstr(json, "\"frm\":true") ||
        !strstr(json, "\"cnr_db\":24.5") ||
        !strstr(json, "\"mode\":\"radio\"") ||
        !strstr(json, "\"audio_pin\":true") ||
        !strstr(json, "\"audio_usb\":false") ||
        !strstr(json, "\"dnr\":false,\"usb_mode\":\"monitor\",\"usb_ip\":\"\",\"usb_link\":false,") ||
        !strstr(json, "\"ntp_stratum\":1,\"stratum\":1,\"ntp\":false,") ||
        !strstr(json, "\"wifi_rssi\":-52") ||
        !strstr(json, "\"ip\":\"192.168.1.42\"") ||
        !strstr(json, "\"ssid\":\"Dom\\\"WiFi\\\\1\"") ||
        !strstr(json, "\"hostname\":\"\"") ||
        !strstr(json, "\"auto_sync\":false,\"sync_window_min\":null,\"sync_window_dur_s\":0,") ||
        !strstr(json, "\"patch\":false,\"am_patch\":false,\"patch_crc\":\"00000000\",\"am_patch_crc\":\"00000000\",\"patch_bytes\":0,\"am_patch_bytes\":0,\"ssb_on\":false,\"am_on\":false,\"usb_power\":false,\"si4732_ok\":false,\"vbat_mv\":0}")) {
        fprintf(stderr, "JSON was: %s\n", json);
        return fail("JSON output missing expected fields or escaping");
    }

    /* ATS-Mini V4: hostname + hourly xx:57 / 180 s time-listen window in /api/status */
    snprintf(st.hostname, sizeof st.hostname, "%s", NET_PROTO_HOSTNAME_ATS_MINI);
    st.auto_sync = 1;
    st.sync_window_min = 57;
    st.sync_window_dur_s = 180;
    snprintf(st.ssid, sizeof st.ssid, "%s", "Lodz-Zolc-Gesla-Jazn-225kHz-XYZW");
    /* Zegar NTP USB mode: USB-NCM address, NTP server, SI4732 signal, ADC health, heap. */
    snprintf(st.usb_mode, sizeof st.usb_mode, "%s", "ntp");
    snprintf(st.usb_ip, sizeof st.usb_ip, "%s", "192.168.7.1");
    st.usb_link = 1;
    st.usb_custom_mask = 5;
    snprintf(st.usb_funcs, sizeof st.usb_funcs, "%s", "NTP+Radio+NMEA");
    snprintf(st.radio, sizeof st.radio, "%s", "eczas");
    st.ntp_active = 1;
    st.ntp_requests = 4294967295u;
    st.rssi_dbuv = 38;
    st.snr_db = 21;
    st.adc_ovf = 0u;
    st.adc_miss = 0u;
    st.heap_free = 4294967295u;
    st.heap_min = 4294967295u;
    st.uptime_s = 4294967295u;
    st.patch_loaded = 1;
    st.am_patch_loaded = 0;
    st.patch_crc = 0xA1B2C3D4u;
    st.am_patch_crc = 0u;
    st.patch_bytes = 15832u;
    st.am_patch_bytes = 0u;
    st.ssb_patch_active = 1;
    st.am_patch_active = 0;
    st.usb_power = 1;
    st.si4732_ok = 1;
    st.vbat_mv = 4080;
    snprintf(st.ip, sizeof st.ip, "%s", "192.168.100.200");
    snprintf(st.time_utc, sizeof st.time_utc, "%s", "2026-12-31T23:59:60Z");
    n = net_proto_format_status_json(&st, json, sizeof json);
    /* wifi_services.c http_status_handler formats into char json[1280] */
    if (n <= 0 || n >= 1280 ||
        !strstr(json, "\"usb_mode\":\"ntp\",\"usb_ip\":\"192.168.7.1\",\"usb_link\":true,"
                      "\"usb_custom_mask\":5,\"usb_funcs\":\"NTP+Radio+NMEA\",\"radio\":\"eczas\",") ||
        !strstr(json, "\"ntp_stratum\":1,\"stratum\":1,\"ntp\":true,\"ntp_requests\":4294967295,") ||
        !strstr(json, "\"rssi_dbuv\":38,\"snr_db\":21,") ||
        !strstr(json, "\"adc_ovf\":0,\"adc_miss\":0,\"heap_free\":4294967295,") ||
        !strstr(json, "\"hostname\":\"eczas-ats-mini-serwer\"") ||
        !strstr(json, "\"auto_sync\":true,\"sync_window_min\":57,\"sync_window_dur_s\":180,") ||
        !strstr(json, "\"patch\":true,\"am_patch\":false,\"patch_crc\":\"A1B2C3D4\",\"am_patch_crc\":\"00000000\",\"patch_bytes\":15832,\"am_patch_bytes\":0,\"ssb_on\":true,\"am_on\":false,\"usb_power\":true,\"si4732_ok\":true,\"vbat_mv\":4080}")) {
        fprintf(stderr, "JSON was: %s\n", json);
        return fail("JSON must expose hostname and sync window");
    }
    st.am_patch_loaded = 1;
    st.am_patch_active = 1;
    st.am_patch_crc = 0x01020304u;
    st.am_patch_bytes = 8840u;
    n = net_proto_format_status_json(&st, json, sizeof json);
    if (n <= 0 || n >= 1280 ||
        !strstr(json, "\"am_patch\":true") ||
        !strstr(json, "\"am_on\":true")) {
        fprintf(stderr, "JSON was: %s\n", json);
        return fail("JSON must report an active AM patch");
    }

    /* Device names and RFC 1123 hostname validation */
    if (!net_proto_hostname_valid(NET_PROTO_HOSTNAME_ATS_MINI) ||
        !net_proto_hostname_valid(NET_PROTO_HOSTNAME_XIAO) ||
        strcmp(NET_PROTO_HOSTNAME_ATS_MINI, "eczas-ats-mini-serwer") != 0 ||
        strcmp(NET_PROTO_AP_SSID_XIAO, "eCzas-225kHz") != 0 ||
        net_proto_hostname_valid("") || net_proto_hostname_valid(NULL) ||
        net_proto_hostname_valid("-eczas") || net_proto_hostname_valid("eczas-") ||
        net_proto_hostname_valid("eczas serwer") || net_proto_hostname_valid("eczas_ats") ||
        net_proto_hostname_valid("e\xC5\x82" "czas") ||
        net_proto_hostname_valid("a23456789012345678901234567890123") ||
        !net_proto_hostname_valid("a2345678901234567890123456789012"))
        return fail("hostname validation");

    /* Truncation guard */
    if (net_proto_format_status_json(&st, small, sizeof small) != -1)
        return fail("JSON formatter must fail cleanly on undersized buffer");

    /* NaN safety */
    st.cnr_db = (float)NAN;
    if (net_proto_format_status_json(&st, json, sizeof json) <= 0 ||
        !strstr(json, "\"cnr_db\":0.0"))
        return fail("JSON formatter must sanitize NaN floats");

    /* Wi-Fi CLI parser tests */
    {
        net_wifi_cmd_t cmd;

        if (net_proto_parse_wifi_cmd("wifi on\r\n", &cmd) != NET_WIFI_CMD_ON)
            return fail("WIFI ON parse failed");
        if (net_proto_parse_wifi_cmd("  WIFI   OFF ", &cmd) != NET_WIFI_CMD_OFF)
            return fail("WIFI OFF parse failed");
        if (net_proto_parse_wifi_cmd("WiFi status", &cmd) != NET_WIFI_CMD_STATUS)
            return fail("WIFI STATUS parse failed");
        if (net_proto_parse_wifi_cmd("WIFI ON extra", &cmd) != NET_WIFI_CMD_NONE)
            return fail("WIFI ON with trailing args must fail");

        if (net_proto_parse_wifi_cmd("wifi set HomeNet_5G AbC123!@#", &cmd) != NET_WIFI_CMD_SET ||
            strcmp(cmd.ssid, "HomeNet_5G") != 0 ||
            strcmp(cmd.pass, "AbC123!@#") != 0)
            return fail("WIFI SET case-preserving parse failed");

        /* Open network (empty password allowed) */
        if (net_proto_parse_wifi_cmd("WIFI SET OpenCafe", &cmd) != NET_WIFI_CMD_SET ||
            strcmp(cmd.ssid, "OpenCafe") != 0 ||
            strcmp(cmd.pass, "") != 0)
            return fail("WIFI SET open network failed");

        /* Quoted SSID with spaces */
        if (net_proto_parse_wifi_cmd("WIFI SET \"Moja Siec\" \"Haslo 123\"", &cmd) != NET_WIFI_CMD_SET ||
            strcmp(cmd.ssid, "Moja Siec") != 0 ||
            strcmp(cmd.pass, "Haslo 123") != 0)
            return fail("WIFI SET quoted args failed");

        /* Missing SSID or overlong SSID (>32) or overlong pass (>63) must be rejected */
        if (net_proto_parse_wifi_cmd("WIFI SET   ", &cmd) != NET_WIFI_CMD_NONE)
            return fail("WIFI SET empty SSID must be rejected");
        if (net_proto_parse_wifi_cmd("WIFI SET 123456789012345678901234567890123 pass", &cmd) != NET_WIFI_CMD_NONE)
            return fail("WIFI SET >32 char SSID must be rejected");
        if (net_proto_parse_wifi_cmd(
                "WIFI SET ok 1234567890123456789012345678901234567890123456789012345678901234",
                &cmd) != NET_WIFI_CMD_NONE)
            return fail("WIFI SET >63 char pass must be rejected");
    }

    return 0;
}

int main(void)
{
    if (test_ntp_stratum1_and_leap() != 0)
        return 1;
    if (test_ntp_recv_xmit_and_extrapolate() != 0)
        return 1;
    if (test_ntp_unsync_and_malformed() != 0)
        return 1;
    if (test_wav_streaming_header() != 0)
        return 1;
    if (test_pcm_ringbuf() != 0)
        return 1;
    if (test_status_json_and_wifi_cli() != 0)
        return 1;
    printf("net_proto: OK\n");
    return 0;
}
