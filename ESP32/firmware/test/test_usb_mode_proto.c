#include "usb_mode_proto.h"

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

    if (USB_MODE_COUNT != 2 || USB_MODE_DEFAULT != USB_MODE_MONITOR)
        return fail("two modes, fresh-flash default Monitor");
    if (usb_mode_sanitize(-1) != USB_MODE_MONITOR || usb_mode_sanitize(2) != USB_MODE_MONITOR ||
        usb_mode_sanitize(255) != USB_MODE_MONITOR || usb_mode_sanitize(1) != USB_MODE_NTP)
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
        if (mi->has_cdc == mi->has_ncm)
            return fail("each mode exposes exactly one function (CDC-ACM or CDC-NCM)");
    }
    if (mon->pid != 0x4001u || ntp->pid != 0x4002u || ECZAS_USB_VID != 0x303Au)
        return fail("VID/PID table");
    if (!mon->has_cdc || !ntp->has_ncm || strcmp(ntp->profile, "CDC-NCM") != 0 ||
        strcmp(mon->profile, "CDC-ACM") != 0)
        return fail("interface flags / profile");
    if (strcmp(usb_mode_token(USB_MODE_NTP), "ntp") != 0 ||
        strcmp(usb_mode_label_pl(USB_MODE_NTP), "Zegar NTP") != 0 ||
        strcmp(usb_mode_label_pl(USB_MODE_MONITOR), "Monitor") != 0)
        return fail("token / Polish label");
    if (usb_mode_next(USB_MODE_NTP, 1) != USB_MODE_MONITOR ||
        usb_mode_next(USB_MODE_MONITOR, -1) != USB_MODE_NTP ||
        usb_mode_next(USB_MODE_MONITOR, 1) != USB_MODE_NTP ||
        usb_mode_next(USB_MODE_MONITOR, 5) != USB_MODE_NTP ||
        usb_mode_next(USB_MODE_NTP, -4) != USB_MODE_NTP)
        return fail("usb_mode_next toggles Monitor <-> Zegar NTP both ways");
    return 0;
}

static int test_legacy_nvs(void)
{
    /* v2.2.x: 0 Monitor, 1 Czas NMEA, 2 Radio UAC1, 3 Radio+Czas. */
    if (usb_mode_from_nvs(0) != USB_MODE_MONITOR || usb_mode_from_nvs(1) != USB_MODE_NTP ||
        usb_mode_from_nvs(2) != USB_MODE_MONITOR || usb_mode_from_nvs(3) != USB_MODE_NTP)
        return fail("v2.2 NVS values map to Monitor / Zegar NTP");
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
    return 0;
}

static int test_cmd_parse(void)
{
    static const struct {
        const char *line;
        usb_cmd_kind_t kind;
        eczas_usb_mode_t mode;
    } cases[] = {
        { "USB MODE MONITOR", USB_CMD_SET_MODE, USB_MODE_MONITOR },
        { "USB MODE NTP", USB_CMD_SET_MODE, USB_MODE_NTP },
        { "  usb   mode   time \r\n", USB_CMD_SET_MODE, USB_MODE_NTP },
        { "USB MODE CZAS", USB_CMD_SET_MODE, USB_MODE_NTP },
        { "usb mode zegar ntp", USB_CMD_SET_MODE, USB_MODE_NTP },
        { "USB MODE NCM", USB_CMD_SET_MODE, USB_MODE_NTP },
        { "USB MODE NMEA", USB_CMD_SET_MODE, USB_MODE_NTP },
        { "USB MODE 1", USB_CMD_SET_MODE, USB_MODE_NTP },
        { "USB MODE 0", USB_CMD_SET_MODE, USB_MODE_MONITOR },
        { "USB MODE RADIO", USB_CMD_BAD_MODE, USB_MODE_MONITOR },
        { "USB MODE RADIO_TIME", USB_CMD_BAD_MODE, USB_MODE_MONITOR },
        { "USB MODE AUDIO", USB_CMD_BAD_MODE, USB_MODE_MONITOR },
        { "USB MODE 2", USB_CMD_BAD_MODE, USB_MODE_MONITOR },
        { "USB MODE BOOT", USB_CMD_BAD_MODE, USB_MODE_MONITOR },
        { "USB STATUS", USB_CMD_STATUS, USB_MODE_MONITOR },
        { "usb mode", USB_CMD_STATUS, USB_MODE_MONITOR },
        { "BOOTLOADER", USB_CMD_BOOTLOADER, USB_MODE_MONITOR },
        { "bootloader\n", USB_CMD_BOOTLOADER, USB_MODE_MONITOR },
        { "USB BOOT", USB_CMD_BOOTLOADER, USB_MODE_MONITOR },
        { "MODE RADIO", USB_CMD_NONE, USB_MODE_MONITOR },
        { "AUDIO USB ON", USB_CMD_NONE, USB_MODE_MONITOR },
        { "STATUS", USB_CMD_NONE, USB_MODE_MONITOR },
        { "BOOTLOADERX", USB_CMD_NONE, USB_MODE_MONITOR },
        { "", USB_CMD_NONE, USB_MODE_MONITOR },
    };
    char longline[96];

    for (size_t i = 0u; i < sizeof cases / sizeof cases[0]; ++i) {
        eczas_usb_mode_t m = USB_MODE_MONITOR;
        usb_cmd_kind_t k = usb_mode_parse_cmd(cases[i].line, &m);
        if (k != cases[i].kind) {
            fprintf(stderr, "line '%s': kind %d want %d\n", cases[i].line, (int)k, (int)cases[i].kind);
            return fail("usb_mode_parse_cmd kind");
        }
        if (k == USB_CMD_SET_MODE && m != cases[i].mode)
            return fail("usb_mode_parse_cmd mode");
    }
    if (usb_mode_parse_cmd(NULL, NULL) != USB_CMD_NONE)
        return fail("NULL line");
    memset(longline, 'A', sizeof longline - 1u);
    longline[sizeof longline - 1u] = '\0';
    memcpy(longline, "USB MODE ", 9);
    if (usb_mode_parse_cmd(longline, NULL) != USB_CMD_NONE)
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
    size_t n = usb_mode_format_status(buf, sizeof buf, USB_MODE_NTP);

    if (n == 0u || strcmp(buf, "USB mode=ntp pid=0x4002 vid=0x303A profile=CDC-NCM cdc=0 ncm=1 "
                               "ip=192.168.7.1 product=\"PCSK-225 Zegar NTP\"") != 0) {
        fprintf(stderr, "%s\n", buf);
        return fail("NTP status line");
    }
    n = usb_mode_format_status(buf, sizeof buf, USB_MODE_MONITOR);
    if (n == 0u || strcmp(buf, "USB mode=monitor pid=0x4001 vid=0x303A profile=CDC-ACM cdc=1 ncm=0 "
                               "ip=- product=\"PCSK-225 Monitor\"") != 0) {
        fprintf(stderr, "%s\n", buf);
        return fail("Monitor status line");
    }
    n = usb_mode_format_status(tiny, sizeof tiny, USB_MODE_MONITOR);
    if (n != sizeof tiny - 1u || tiny[sizeof tiny - 1u] != '\0')
        return fail("status truncation");
    /* Monitor keeps the historic serial (existing COM-port binding). */
    if (usb_mode_serial(ser, sizeof ser, mac, USB_MODE_MONITOR) != 12u || strcmp(ser, "C49E7E09ACE0") != 0)
        return fail("Monitor serial");
    if (usb_mode_serial(ser, sizeof ser, mac, USB_MODE_NTP) != 15u || strcmp(ser, "C49E7E09ACE0NCM") != 0)
        return fail("Zegar NTP serial");
    if (usb_mode_serial(tiny, sizeof tiny, mac, USB_MODE_NTP) != sizeof tiny - 1u)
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

int main(void)
{
    if (test_mode_table_and_sanitize() != 0)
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