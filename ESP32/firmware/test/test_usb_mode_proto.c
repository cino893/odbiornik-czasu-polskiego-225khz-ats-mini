#include "usb_audio_proto.h"
#include "usb_mode_proto.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fail(const char *msg)
{
    fprintf(stderr, "FAIL: %s\n", msg);
    return 1;
}

static int test_mode_table_and_sanitize(void)
{
    const eczas_usb_mode_info_t *mon = usb_mode_info(USB_MODE_MONITOR);
    const eczas_usb_mode_info_t *ntp = usb_mode_info(USB_MODE_NTP);
    const eczas_usb_mode_info_t *cus = usb_mode_info(USB_MODE_CUSTOM);

    if (USB_MODE_COUNT != 3 || USB_MODE_DEFAULT != USB_MODE_MONITOR)
        return fail("three modes, fresh-flash default Monitor");
    if (usb_mode_sanitize(-1) != USB_MODE_MONITOR || usb_mode_sanitize(3) != USB_MODE_MONITOR ||
        usb_mode_sanitize(255) != USB_MODE_MONITOR || usb_mode_sanitize(1) != USB_MODE_NTP ||
        usb_mode_sanitize(2) != USB_MODE_CUSTOM)
        return fail("out-of-range values fall back to Monitor");
    for (int m = 0; m < (int)USB_MODE_COUNT; ++m) {
        const eczas_usb_mode_info_t *mi = usb_mode_info((eczas_usb_mode_t)m);
        if (mi->mode != (eczas_usb_mode_t)m)
            return fail("mode table order");
        if (strlen(mi->product) > 31u)
            return fail("iProduct must fit the 32-char string descriptor buffer");
        for (const char *p = mi->product; *p; ++p) {
            if ((unsigned char)*p < 0x20u || (unsigned char)*p > 0x7Eu)
                return fail("iProduct is ASCII only");
        }
        if (m != (int)USB_MODE_CUSTOM && mi->has_cdc == mi->has_ncm)
            return fail("Monitor / Zegar NTP expose exactly one function (CDC-ACM or CDC-NCM)");
    }
    if (mon->pid != 0x4001u || ntp->pid != 0x4002u || cus->pid != 0x4003u || ECZAS_USB_VID != 0x303Au)
        return fail("VID/PID table");
    if (strcmp(cus->token, "custom") != 0 || strcmp(cus->label_pl, "Własny") != 0 || cus->has_ncm ||
        cus->has_uac || cus->has_cdc)
        return fail("generic Własny row carries no function flags");
    if (!mon->has_cdc || !ntp->has_ncm || strcmp(ntp->profile, "CDC-NCM") != 0 ||
        strcmp(mon->profile, "CDC-ACM") != 0)
        return fail("interface flags / profile");
    if (strcmp(usb_mode_token(USB_MODE_NTP), "ntp") != 0 ||
        strcmp(usb_mode_label_pl(USB_MODE_NTP), "Zegar NTP") != 0 ||
        strcmp(usb_mode_label_pl(USB_MODE_MONITOR), "Monitor") != 0)
        return fail("token / Polish label");
    if (usb_mode_next(USB_MODE_NTP, 1) != USB_MODE_CUSTOM ||
        usb_mode_next(USB_MODE_CUSTOM, 1) != USB_MODE_MONITOR ||
        usb_mode_next(USB_MODE_MONITOR, -1) != USB_MODE_CUSTOM ||
        usb_mode_next(USB_MODE_MONITOR, 1) != USB_MODE_NTP ||
        usb_mode_next(USB_MODE_MONITOR, 4) != USB_MODE_NTP ||
        usb_mode_next(USB_MODE_NTP, -4) != USB_MODE_MONITOR)
        return fail("usb_mode_next cycles Monitor -> Zegar NTP -> Własny both ways");
    return 0;
}

/* Własny: mask rules vs. the ESP32-S3 OTG FS budget (EP0 + 4 IN endpoints). */
static int test_custom_mask(void)
{
    static const struct {
        int mask;
        unsigned in_eps;
        bool valid;
        uint8_t sane;
        const char *profile;
        const char *funcs;
    } rows[] = {
        { 0, 0u, false, USB_CUST_NTP, "CDC-NCM", "-" },
        { 1, 2u, true, 1u, "CDC-NCM", "NTP" },
        { 2, 1u, false, 3u, "NCM+UAC1", "Radio" },
        { 3, 3u, true, 3u, "NCM+UAC1", "NTP+Radio" },
        { 4, 2u, true, 4u, "CDC-ACM-NMEA", "NMEA" },
        { 5, 4u, true, 5u, "NCM+CDC-NMEA", "NTP+NMEA" },
        { 6, 3u, true, 6u, "UAC1+CDC-NMEA", "Radio+NMEA" },
        { 7, 5u, false, 3u, "NCM+UAC1", "NTP+Radio+NMEA" },
        { 8, 0u, false, USB_CUST_NTP, "CDC-NCM", "-" },
        { 255, 5u, false, USB_CUST_NTP, "CDC-NCM", "NTP+Radio+NMEA" },
        { -1, 5u, false, USB_CUST_NTP, "CDC-NCM", "NTP+Radio+NMEA" },
    };
    char buf[24];
    uint8_t m = 0u;

    for (size_t i = 0u; i < sizeof rows / sizeof rows[0]; ++i) {
        const eczas_usb_mode_info_t *mi = usb_mode_resolve(USB_MODE_CUSTOM, rows[i].mask);

        if (rows[i].mask >= 0 && rows[i].mask <= 7 && usb_custom_in_eps(rows[i].mask) != rows[i].in_eps)
            return fail("IN endpoint count");
        if (usb_custom_mask_valid(rows[i].mask) != rows[i].valid || usb_custom_sanitize(rows[i].mask) != rows[i].sane)
            return fail("mask validation / sanitize");
        if (strcmp(mi->profile, rows[i].profile) != 0 || mi->pid != ECZAS_USB_PID_CUSTOM ||
            mi->mode != USB_MODE_CUSTOM || strcmp(mi->token, "custom") != 0)
            return fail("Własny layout row");
        if (rows[i].mask >= 0 && rows[i].mask <= 7) {
            (void)usb_custom_format(buf, sizeof buf, rows[i].mask);
            if (strcmp(buf, rows[i].funcs) != 0)
                return fail("usb_custom_format");
        }
        if (usb_custom_in_eps(rows[i].sane) > ECZAS_USB_EP_IN_MAX || (rows[i].sane & USB_CUST_CONTROL) == 0u)
            return fail("sanitized mask always fits and keeps a command channel");
        if (mi->has_ncm != ((rows[i].sane & USB_CUST_NTP) != 0u) ||
            mi->has_uac != ((rows[i].sane & USB_CUST_AUDIO) != 0u) ||
            mi->cdc_is_nmea != ((rows[i].sane & USB_CUST_NMEA) != 0u) || mi->has_cdc != mi->cdc_is_nmea)
            return fail("function flags follow the mask");
        if (strlen(mi->product) > 31u)
            return fail("Własny iProduct fits 32 chars");
    }
    if (USB_CUST_DEFAULT != (USB_CUST_NTP | USB_CUST_AUDIO) || USB_CUST_FALLBACK != USB_CUST_NTP ||
        ECZAS_USB_EP_IN_MAX != 4u)
        return fail("default NTP + Radio, fallback NTP, 4 IN endpoints");
    if (usb_mode_resolve(USB_MODE_NTP, 6) != usb_mode_info(USB_MODE_NTP) ||
        usb_mode_resolve(USB_MODE_MONITOR, 3) != usb_mode_info(USB_MODE_MONITOR))
        return fail("the mask only matters in Własny");

    /* Checkbox toggles: last function / command channel stays, 5-IN partner drop. */
    if (usb_custom_set(USB_CUST_NTP, USB_CUST_NTP, false) != USB_CUST_NTP ||
        usb_custom_set(3, USB_CUST_NTP, false) != 3u || usb_custom_set(6, USB_CUST_NMEA, false) != 6u)
        return fail("switching off the last command channel is refused");
    if (usb_custom_set(3, USB_CUST_AUDIO, false) != 1u || usb_custom_set(6, USB_CUST_AUDIO, false) != 4u ||
        usb_custom_set(5, USB_CUST_NTP, false) != 4u)
        return fail("switch off");
    if (usb_custom_set(3, USB_CUST_NMEA, true) != 6u || usb_custom_set(6, USB_CUST_NTP, true) != 3u ||
        usb_custom_set(5, USB_CUST_AUDIO, true) != 3u)
        return fail("5-IN mask drops the NTP <-> NMEA partner");
    if (usb_custom_set(1, USB_CUST_NMEA, true) != 5u || usb_custom_set(4, USB_CUST_AUDIO, true) != 6u ||
        usb_custom_set(1, USB_CUST_AUDIO, true) != 3u || usb_custom_set(3, USB_CUST_AUDIO, true) != 3u)
        return fail("switch on");
    if (usb_custom_set(3, 0u, true) != 3u || usb_custom_set(3, 3u, false) != 3u || usb_custom_set(0, 0x08u, true) != 1u)
        return fail("not a single known bit -> unchanged (sanitized)");

    /* Lists for USB CUSTOM / POST /api/usb?mask= */
    if (!usb_custom_parse_list("ntp audio", &m) || m != 3u || !usb_custom_parse_list("NMEA+Radio", &m) || m != 6u ||
        !usb_custom_parse_list(" www , nmea ", &m) || m != 5u || !usb_custom_parse_list("4", &m) || m != 4u ||
        !usb_custom_parse_list("ntp,ntp", &m) || m != 1u)
        return fail("parse list");
    if (usb_custom_parse_list("audio", &m) || usb_custom_parse_list("ntp audio nmea", &m) ||
        usb_custom_parse_list("7", &m) || usb_custom_parse_list("2", &m) || usb_custom_parse_list("0", &m) ||
        usb_custom_parse_list("", &m) || usb_custom_parse_list(NULL, &m) || usb_custom_parse_list("ntp video", &m) ||
        usb_custom_parse_list("103", &m) || usb_custom_parse_list("nmeanmeanmeanmea", &m))
        return fail("invalid lists are rejected");
    return 0;
}

static int test_legacy_nvs(void)
{
    /* v3.1: 0 Monitor, 1 Zegar NTP, 2 Własny; v2.2.x: 1 Czas NMEA, 2 Radio UAC1, 3 Radio+Czas. */
    if (usb_mode_from_nvs(0) != USB_MODE_MONITOR || usb_mode_from_nvs(1) != USB_MODE_NTP ||
        usb_mode_from_nvs(2) != USB_MODE_CUSTOM || usb_mode_from_nvs(3) != USB_MODE_NTP)
        return fail("NVS values map to Monitor / Zegar NTP / Własny");
    if (usb_mode_from_nvs(4) != USB_MODE_MONITOR || usb_mode_from_nvs(255) != USB_MODE_MONITOR ||
        usb_mode_from_nvs(-7) != USB_MODE_MONITOR)
        return fail("corrupt NVS values fall back to Monitor");
    return 0;
}

static int test_after_patch(void)
{
    if (usb_mode_after_patch(USB_MODE_MONITOR, true) != USB_MODE_NTP)
        return fail("patch OK in Monitor -> Zegar NTP");
    if (usb_mode_after_patch(USB_MODE_MONITOR, false) != USB_MODE_MONITOR)
        return fail("failed patch keeps Monitor");
    if (usb_mode_after_patch(USB_MODE_NTP, true) != USB_MODE_NTP ||
        usb_mode_after_patch((eczas_usb_mode_t)9, true) != USB_MODE_NTP)
        return fail("Zegar NTP stays; garbage is sanitized first");
    if (usb_mode_after_patch(USB_MODE_CUSTOM, true) != USB_MODE_CUSTOM)
        return fail("Własny stays as the user configured it");
    return 0;
}

static int test_cmd_parse(void)
{
    static const struct {
        const char *line;
        usb_cmd_kind_t kind;
        eczas_usb_mode_t mode;
        uint8_t mask;
    } cases[] = {
        { "USB MODE MONITOR", USB_CMD_SET_MODE, USB_MODE_MONITOR, 0u },
        { "USB MODE NTP", USB_CMD_SET_MODE, USB_MODE_NTP, 0u },
        { "  usb   mode   time \r\n", USB_CMD_SET_MODE, USB_MODE_NTP, 0u },
        { "USB MODE CZAS", USB_CMD_SET_MODE, USB_MODE_NTP, 0u },
        { "usb mode zegar ntp", USB_CMD_SET_MODE, USB_MODE_NTP, 0u },
        { "USB MODE NCM", USB_CMD_SET_MODE, USB_MODE_NTP, 0u },
        { "USB MODE NMEA", USB_CMD_SET_MODE, USB_MODE_NTP, 0u },
        { "USB MODE 1", USB_CMD_SET_MODE, USB_MODE_NTP, 0u },
        { "USB MODE 0", USB_CMD_SET_MODE, USB_MODE_MONITOR, 0u },
        { "USB MODE CUSTOM", USB_CMD_SET_MODE, USB_MODE_CUSTOM, 0u },
        { "usb mode wlasny", USB_CMD_SET_MODE, USB_MODE_CUSTOM, 0u },
        { "USB MODE 2", USB_CMD_SET_MODE, USB_MODE_CUSTOM, 0u },
        { "USB MODE RADIO", USB_CMD_BAD_MODE, USB_MODE_MONITOR, 0u },
        { "USB MODE RADIO_TIME", USB_CMD_BAD_MODE, USB_MODE_MONITOR, 0u },
        { "USB MODE AUDIO", USB_CMD_BAD_MODE, USB_MODE_MONITOR, 0u },
        { "USB MODE 3", USB_CMD_BAD_MODE, USB_MODE_MONITOR, 0u },
        { "USB MODE BOOT", USB_CMD_BAD_MODE, USB_MODE_MONITOR, 0u },
        { "USB CUSTOM NTP AUDIO", USB_CMD_SET_CUSTOM, USB_MODE_CUSTOM, 3u },
        { "usb custom nmea+radio", USB_CMD_SET_CUSTOM, USB_MODE_CUSTOM, 6u },
        { "USB CUSTOM NTP,NMEA", USB_CMD_SET_CUSTOM, USB_MODE_CUSTOM, 5u },
        { "USB CUSTOM MASK 4", USB_CMD_SET_CUSTOM, USB_MODE_CUSTOM, 4u },
        { "USB CUSTOM 1", USB_CMD_SET_CUSTOM, USB_MODE_CUSTOM, 1u },
        { "USB CUSTOM MASK 7", USB_CMD_BAD_CUSTOM, USB_MODE_MONITOR, 0u },
        { "USB CUSTOM NTP AUDIO NMEA", USB_CMD_BAD_CUSTOM, USB_MODE_MONITOR, 0u },
        { "USB CUSTOM AUDIO", USB_CMD_BAD_CUSTOM, USB_MODE_MONITOR, 0u },
        { "USB CUSTOM MASK", USB_CMD_BAD_CUSTOM, USB_MODE_MONITOR, 0u },
        { "USB CUSTOM FOO", USB_CMD_BAD_CUSTOM, USB_MODE_MONITOR, 0u },
        { "USB CUSTOM", USB_CMD_STATUS, USB_MODE_MONITOR, 0u },
        { "USB STATUS", USB_CMD_STATUS, USB_MODE_MONITOR, 0u },
        { "usb mode", USB_CMD_STATUS, USB_MODE_MONITOR, 0u },
        { "BOOTLOADER", USB_CMD_BOOTLOADER, USB_MODE_MONITOR, 0u },
        { "bootloader\n", USB_CMD_BOOTLOADER, USB_MODE_MONITOR, 0u },
        { "USB BOOT", USB_CMD_BOOTLOADER, USB_MODE_MONITOR, 0u },
        { "MODE RADIO", USB_CMD_NONE, USB_MODE_MONITOR, 0u },
        { "AUDIO USB ON", USB_CMD_NONE, USB_MODE_MONITOR, 0u },
        { "STATUS", USB_CMD_NONE, USB_MODE_MONITOR, 0u },
        { "BOOTLOADERX", USB_CMD_NONE, USB_MODE_MONITOR, 0u },
        { "", USB_CMD_NONE, USB_MODE_MONITOR, 0u },
    };
    char longline[96];

    for (size_t i = 0u; i < sizeof cases / sizeof cases[0]; ++i) {
        eczas_usb_mode_t m = USB_MODE_MONITOR;
        uint8_t mask = 0xEEu;
        usb_cmd_kind_t k = usb_mode_parse_cmd(cases[i].line, &m, &mask);
        if (k != cases[i].kind) {
            fprintf(stderr, "line '%s': kind %d want %d\n", cases[i].line, (int)k, (int)cases[i].kind);
            return fail("usb_mode_parse_cmd kind");
        }
        if ((k == USB_CMD_SET_MODE || k == USB_CMD_SET_CUSTOM) && m != cases[i].mode)
            return fail("usb_mode_parse_cmd mode");
        if (k == USB_CMD_SET_CUSTOM ? mask != cases[i].mask : mask != 0xEEu)
            return fail("usb_mode_parse_cmd mask only for USB CUSTOM");
    }
    if (usb_mode_parse_cmd(NULL, NULL, NULL) != USB_CMD_NONE)
        return fail("NULL line");
    if (usb_mode_parse_cmd("USB CUSTOM NTP", NULL, NULL) != USB_CMD_SET_CUSTOM)
        return fail("NULL outputs");
    memset(longline, 'A', sizeof longline - 1u);
    longline[sizeof longline - 1u] = '\0';
    memcpy(longline, "USB MODE ", 9);
    if (usb_mode_parse_cmd(longline, NULL, NULL) != USB_CMD_NONE)
        return fail("over-long line is ignored");
    return 0;
}

static int test_http_target(void)
{
    eczas_usb_mode_t m = USB_MODE_NTP;

    if (usb_mode_parse_target("monitor", &m) != USB_CMD_SET_MODE || m != USB_MODE_MONITOR)
        return fail("mode=monitor");
    if (usb_mode_parse_target("NTP", &m) != USB_CMD_SET_MODE || m != USB_MODE_NTP)
        return fail("mode=NTP");
    if (usb_mode_parse_target("time", &m) != USB_CMD_SET_MODE || m != USB_MODE_NTP)
        return fail("mode=time alias");
    if (usb_mode_parse_target("custom", &m) != USB_CMD_SET_MODE || m != USB_MODE_CUSTOM)
        return fail("mode=custom");
    if (usb_mode_parse_target("boot", &m) != USB_CMD_BOOTLOADER ||
        usb_mode_parse_target("Bootloader", NULL) != USB_CMD_BOOTLOADER)
        return fail("mode=boot");
    if (usb_mode_parse_target("radio", &m) != USB_CMD_BAD_MODE ||
        usb_mode_parse_target("", &m) != USB_CMD_BAD_MODE ||
        usb_mode_parse_target(NULL, &m) != USB_CMD_BAD_MODE ||
        usb_mode_parse_target("monitorxxxxxxxxxxxxxxxxxxxxxxx", &m) != USB_CMD_BAD_MODE)
        return fail("unknown / empty / over-long target");
    return 0;
}

static int test_status_and_serial(void)
{
    char buf[200];
    char tiny[8];
    char ser[24];
    static const uint8_t mac[6] = { 0xC4, 0x9E, 0x7E, 0x09, 0xAC, 0xE0 };
    size_t n = usb_mode_format_status(buf, sizeof buf, USB_MODE_NTP, 3);

    if (n == 0u || strcmp(buf, "USB mode=ntp pid=0x4002 vid=0x303A profile=CDC-NCM cdc=0 ncm=1 uac=0 nmea=0 "
                               "mask=3 ip=192.168.7.1 product=\"PCSK-225 Zegar NTP\"") != 0) {
        fprintf(stderr, "%s\n", buf);
        return fail("NTP status line");
    }
    n = usb_mode_format_status(buf, sizeof buf, USB_MODE_MONITOR, 0);
    if (n == 0u || strcmp(buf, "USB mode=monitor pid=0x4001 vid=0x303A profile=CDC-ACM cdc=1 ncm=0 uac=0 nmea=0 "
                               "mask=1 ip=- product=\"PCSK-225 Monitor\"") != 0) {
        fprintf(stderr, "%s\n", buf);
        return fail("Monitor status line");
    }
    n = usb_mode_format_status(buf, sizeof buf, USB_MODE_CUSTOM, 6);
    if (n == 0u || strcmp(buf, "USB mode=custom pid=0x4003 vid=0x303A profile=UAC1+CDC-NMEA cdc=1 ncm=0 uac=1 "
                               "nmea=1 mask=6 ip=- product=\"PCSK-225 Wlasny Radio+NMEA\"") != 0) {
        fprintf(stderr, "%s\n", buf);
        return fail("Własny status line");
    }
    n = usb_mode_format_status(tiny, sizeof tiny, USB_MODE_MONITOR, 3);
    if (n != sizeof tiny - 1u || tiny[sizeof tiny - 1u] != '\0')
        return fail("status truncation");
    /* Monitor keeps the historic serial (existing COM-port binding). */
    if (usb_mode_serial(ser, sizeof ser, mac, USB_MODE_MONITOR, 3) != 12u || strcmp(ser, "C49E7E09ACE0") != 0)
        return fail("Monitor serial");
    if (usb_mode_serial(ser, sizeof ser, mac, USB_MODE_NTP, 3) != 15u || strcmp(ser, "C49E7E09ACE0NCM") != 0)
        return fail("Zegar NTP serial");
    /* Every Własny interface layout gets its own Windows device node. */
    for (int k = 1; k <= 6; ++k) {
        char want[24];
        int s = (int)usb_custom_sanitize(k);

        snprintf(want, sizeof want, "C49E7E09ACE0K%d", s);
        if (usb_mode_serial(ser, sizeof ser, mac, USB_MODE_CUSTOM, k) != 14u || strcmp(ser, want) != 0)
            return fail("Własny serial <MAC>K<mask>");
    }
    if (usb_mode_serial(tiny, sizeof tiny, mac, USB_MODE_NTP, 3) != sizeof tiny - 1u)
        return fail("serial truncation");
    return 0;
}

static int test_net_mac(void)
{
    static const uint8_t uni[6] = { 0xC4, 0x9E, 0x7E, 0x09, 0xAC, 0xE3 };
    static const uint8_t local[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
    static const uint8_t mcast[6] = { 0x01, 0x00, 0x5E, 0x00, 0x00, 0x01 };
    uint8_t h[6];
    char s[13];

    usb_net_host_mac(uni, h);
    if (h[0] != 0xC6 || memcmp(h + 1, uni + 1, 5) != 0)
        return fail("universal MAC -> locally administered host MAC");
    usb_net_host_mac(local, h);
    if ((h[0] & 0x03u) != 0x02u || memcmp(h, local, 6) == 0)
        return fail("already-local MAC still yields a different host MAC");
    usb_net_host_mac(mcast, h);
    if ((h[0] & 0x01u) != 0u || (h[0] & 0x02u) == 0u)
        return fail("host MAC is unicast + locally administered");
    usb_net_mac_string(uni, s);
    if (strcmp(s, "C49E7E09ACE3") != 0)
        return fail("iMACAddress string");
    if (strcmp(ECZAS_USB_NET_IP_STR, "192.168.7.1") != 0 || ECZAS_USB_NET_DEV != 1u ||
        ECZAS_USB_NET_POOL_FIRST <= ECZAS_USB_NET_DEV || ECZAS_USB_NET_POOL_LAST >= 255u)
        return fail("USB network plan");
    return 0;
}
static int test_line_tracker(void)
{
    usb_line_tracker_t t;

    /* 1200-baud touch: open (DTR=1), set 1200, close (DTR=0). */
    usb_line_init(&t, false);
    if (usb_line_on_state(&t, true, true, 0u) != USB_LINE_ACT_NONE)
        return fail("plain open");
    (void)usb_line_on_coding(&t, 1200u, 5u);
    if (usb_line_on_state(&t, false, false, 10u) != USB_LINE_ACT_BOOTLOADER)
        return fail("1200-baud DTR drop must enter the bootloader");

    /* Normal close at 115200 never triggers. */
    usb_line_init(&t, true);
    (void)usb_line_on_state(&t, true, true, 0u);
    if (usb_line_on_state(&t, false, false, 100u) != USB_LINE_ACT_NONE)
        return fail("115200 close is harmless");

    /* esptool-js ClassicReset: (0,1) -> (1,1) -> (1,0). */
    usb_line_init(&t, true);
    (void)usb_line_on_state(&t, false, true, 1000u);
    (void)usb_line_on_state(&t, true, true, 1001u);
    if (usb_line_on_state(&t, true, false, 1100u) != USB_LINE_ACT_BOOTLOADER)
        return fail("esptool classic reset in Monitor mode");

    /* Same sequence with esptool reset disabled is ignored. */
    usb_line_init(&t, false);
    (void)usb_line_on_state(&t, false, true, 1000u);
    if (usb_line_on_state(&t, true, false, 1100u) != USB_LINE_ACT_NONE)
        return fail("esptool sequence ignored when disabled");

    /* Too slow or interrupted by (0,0): ignored; uint32 ms wrap-safe. */
    usb_line_init(&t, true);
    (void)usb_line_on_state(&t, false, true, 0u);
    if (usb_line_on_state(&t, true, false, 1500u) != USB_LINE_ACT_NONE)
        return fail("esptool window is 1 s");
    usb_line_init(&t, true);
    (void)usb_line_on_state(&t, false, true, 0u);
    (void)usb_line_on_state(&t, false, false, 10u);
    if (usb_line_on_state(&t, true, false, 20u) != USB_LINE_ACT_NONE)
        return fail("(0,0) disarms");
    usb_line_init(&t, true);
    (void)usb_line_on_state(&t, false, true, 0xFFFFFF00u);
    if (usb_line_on_state(&t, true, false, 0x00000010u) != USB_LINE_ACT_BOOTLOADER)
        return fail("ms wrap");
    /* Typical terminal open order DTR then RTS: never a trigger. */
    usb_line_init(&t, true);
    if (usb_line_on_state(&t, true, false, 0u) != USB_LINE_ACT_NONE ||
        usb_line_on_state(&t, true, true, 1u) != USB_LINE_ACT_NONE ||
        usb_line_on_state(&t, false, true, 2u) != USB_LINE_ACT_NONE ||
        usb_line_on_state(&t, false, false, 3u) != USB_LINE_ACT_NONE)
        return fail("terminal open/close");
    return 0;
}

static int test_zda(void)
{
    char out[64];
    const char *rmc = "$GPRMC,225446,A,5214.5098,N,02100.0504,E,0.00,000.0,011226,,E,A*7C\r\n";
    size_t n = usb_nmea_zda_from_rmc(rmc, strlen(rmc), out, sizeof out);
    uint8_t cs = 0u;
    unsigned want = 0u;

    if (n == 0u || strncmp(out, "$GPZDA,225446.00,01,12,2026,00,00*", 34) != 0 ||
        strcmp(out + n - 2u, "\r\n") != 0) {
        fprintf(stderr, "%s\n", out);
        return fail("ZDA from active RMC");
    }
    for (const char *p = out + 1; *p != '*'; ++p)
        cs = (uint8_t)(cs ^ (uint8_t)*p);
    if (sscanf(out + 34, "%2X", &want) != 1 || want != cs)
        return fail("ZDA checksum");
    if (usb_nmea_zda_from_rmc("$GPRMC,225446,V,5214.5098,N,02100.0504,E,0.00,000.0,011226,,E,N*6B\r\n",
                              70u, out, sizeof out) != 0u)
        return fail("holdover (V) RMC yields no ZDA");
    if (usb_nmea_zda_from_rmc("$GPRMC,,V,,,,,,,,,,N*53\r\n", 25u, out, sizeof out) != 0u)
        return fail("empty RMC yields no ZDA");
    if (usb_nmea_zda_from_rmc("$GPGGA,1,2,3", 12u, out, sizeof out) != 0u)
        return fail("non-RMC");
    if (usb_nmea_zda_from_rmc(rmc, strlen(rmc), out, 20u) != 0u)
        return fail("small output buffer");
    /* 23:59:60 leap second keeps its 60. */
    n = usb_nmea_zda_from_rmc("$GPRMC,235960,A,5214.5098,N,02100.0504,E,0.00,000.0,311226,,E,A*00",
                              67u, out, sizeof out);
    if (n == 0u || strncmp(out, "$GPZDA,235960.00,31,12,2026,", 28) != 0)
        return fail("leap second ZDA");
    return 0;
}

static double tone_gain_db(float f_hz)
{
    usb_notch_t n;
    double in_e = 0.0;
    double out_e = 0.0;
    const double two_pi = 6.283185307179586;

    usb_notch_init(&n, 8000.0f, ECZAS_NOTCH_HZ, ECZAS_NOTCH_Q);
    for (int i = 0; i < 16000; ++i) {
        int16_t x = (int16_t)lrint(12000.0 * sin(two_pi * (double)f_hz * (double)i / 8000.0));
        int16_t y = usb_notch_process(&n, x);
        if (i >= 8000) {
            in_e += (double)x * (double)x;
            out_e += (double)y * (double)y;
        }
    }
    return 10.0 * log10((out_e + 1e-9) / in_e);
}

static int test_notch(void)
{
    double g_c = tone_gain_db(ECZAS_NOTCH_HZ);
    double g_lo = tone_gain_db(300.0f);
    double g_hi = tone_gain_db(2500.0f);
    double g_near = tone_gain_db(1300.0f);
    usb_notch_t n;

    printf("notch 988.7 Hz %.1f dB | 300 Hz %.2f dB | 1300 Hz %.2f dB | 2500 Hz %.2f dB\n",
           g_c, g_lo, g_near, g_hi);
    if (g_c > -30.0)
        return fail("988.7 Hz carrier whistle must drop by > 30 dB");
    if (fabs(g_lo) > 1.0 || fabs(g_hi) > 1.0)
        return fail("speech band (300 / 2500 Hz) within +-1 dB");
    if (g_near < -6.0)
        return fail("notch must stay narrow (1300 Hz > -6 dB)");
    usb_notch_init(&n, 8000.0f, 5000.0f, 4.0f);
    if (usb_notch_process(&n, 1234) != 1234)
        return fail("invalid notch parameters fall back to pass-through");
    usb_notch_init(&n, 8000.0f, ECZAS_NOTCH_HZ, ECZAS_NOTCH_Q);
    for (int i = 0; i < 200; ++i) {
        int16_t y = usb_notch_process(&n, (i & 1) ? 32767 : -32768);
        (void)y;
    }
    usb_notch_reset(&n);
    if (usb_notch_process(&n, 0) != 0)
        return fail("reset clears state");
    return 0;
}

static int test_upsampler(void)
{
    usb_up2_t up;
    int16_t o[2];
    static const int16_t in[5] = { 1000, 3000, -32768, 32767, 32767 };
    static const int16_t want[10] = { 500, 1000, 2000, 3000, -14884, -32768, 0, 32767, 32767, 32767 };

    usb_up2_init(&up);
    for (int i = 0; i < 5; ++i) {
        usb_up2_process(&up, in[i], o);
        if (o[0] != want[2 * i] || o[1] != want[2 * i + 1]) {
            fprintf(stderr, "i=%d got %d %d\n", i, o[0], o[1]);
            return fail("2x linear interpolation");
        }
    }
    return 0;
}

static int test_ring(void)
{
    static usb_pcm_ring_t r;
    int16_t out[64];
    uint32_t got;

    if (USB_PCM_PRIME_SAMPLES >= USB_PCM_RING_LEN / 2u || USB_PCM_PRIME_SAMPLES * 1000u / ECZAS_AUDIO_IN_RATE_HZ < 200u)
        return fail("prime covers a ~0.2 s demod pass and leaves room for the bursts");
    usb_pcm_ring_init(&r);
    if (usb_pcm_ring_count(&r) != 0u || usb_pcm_ring_pop(&r, out, 64u) != 0u)
        return fail("empty ring");
    for (uint32_t i = 0u; i < USB_PCM_RING_LEN; ++i) {
        if (!usb_pcm_ring_push(&r, (int16_t)i))
            return fail("push into free ring");
    }
    if (usb_pcm_ring_count(&r) != USB_PCM_RING_LEN || usb_pcm_ring_push(&r, 1) || r.dropped != 1u)
        return fail("full ring drops (never overwrites)");
    got = usb_pcm_ring_pop(&r, out, 16u);
    if (got != 16u || out[0] != 0 || out[15] != 15)
        return fail("FIFO order");
    usb_pcm_ring_flush(&r);
    if (usb_pcm_ring_count(&r) != 0u)
        return fail("flush");
    /* Index wrap-around past UINT32_MAX. */
    r.head = r.tail = 0xFFFFFFFFu;
    if (!usb_pcm_ring_push(&r, 7) || !usb_pcm_ring_push(&r, 8) || usb_pcm_ring_count(&r) != 2u)
        return fail("wrap push");
    got = usb_pcm_ring_pop(&r, out, 8u);
    if (got != 2u || out[0] != 7 || out[1] != 8 || r.tail != 1u)
        return fail("wrap pop");
    return 0;
}

int main(void)
{
    if (test_mode_table_and_sanitize() != 0)
        return 1;
    if (test_custom_mask() != 0)
        return 1;
    if (test_zda() != 0 || test_notch() != 0 || test_upsampler() != 0 || test_ring() != 0)
        return 1;
    if (test_legacy_nvs() != 0)
        return 1;
    if (test_after_patch() != 0)
        return 1;
    if (test_cmd_parse() != 0)
        return 1;
    if (test_http_target() != 0)
        return 1;
    if (test_status_and_serial() != 0)
        return 1;
    if (test_net_mac() != 0)
        return 1;
    if (test_line_tracker() != 0)
        return 1;
    printf("usb_mode_proto: OK\n");
    return 0;
}