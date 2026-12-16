#include "usb_mode_proto.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const eczas_usb_mode_info_t USB_MODES[USB_MODE_COUNT] = {
    { USB_MODE_MONITOR, "monitor", "MONITOR", "Monitor",   "PCSK-225 Monitor",
      "CDC-ACM", "",    ECZAS_USB_PID_MONITOR, true,  false },
    { USB_MODE_NTP,     "ntp",     "NTP",     "Zegar NTP", "PCSK-225 Zegar NTP",
      "CDC-NCM", "NCM", ECZAS_USB_PID_NTP,     false, true  },
};

bool usb_mode_is_valid(int mode)
{
    return mode >= 0 && mode < (int)USB_MODE_COUNT;
}

eczas_usb_mode_t usb_mode_sanitize(int mode)
{
    return usb_mode_is_valid(mode) ? (eczas_usb_mode_t)mode : USB_MODE_DEFAULT;
}

eczas_usb_mode_t usb_mode_from_nvs(int stored)
{
    switch (stored) {
    case 1: /* v2.2 Czas (NMEA) */
    case 3: /* v2.2 Radio+Czas composite */
        return USB_MODE_NTP;
    case 0:
    case 2: /* v2.2 Radio (UAC1): audio now lives in the Web Monitor AUD stream */
    default:
        return USB_MODE_MONITOR;
    }
}

const eczas_usb_mode_info_t *usb_mode_info(eczas_usb_mode_t mode)
{
    return &USB_MODES[usb_mode_sanitize((int)mode)];
}

const char *usb_mode_token(eczas_usb_mode_t mode)
{
    return usb_mode_info(mode)->token;
}

const char *usb_mode_label_pl(eczas_usb_mode_t mode)
{
    return usb_mode_info(mode)->label_pl;
}

uint16_t usb_mode_pid(eczas_usb_mode_t mode)
{
    return usb_mode_info(mode)->pid;
}

eczas_usb_mode_t usb_mode_next(eczas_usb_mode_t mode, int delta)
{
    int m = (int)usb_mode_sanitize((int)mode);
    int n = (int)USB_MODE_COUNT;

    m = ((m + delta) % n + n) % n;
    return (eczas_usb_mode_t)m;
}

eczas_usb_mode_t usb_mode_after_patch(eczas_usb_mode_t current, bool patch_ok)
{
    eczas_usb_mode_t cur = usb_mode_sanitize((int)current);

    if (patch_ok && cur == USB_MODE_MONITOR)
        return USB_MODE_NTP;
    return cur;
}

/* Upper-case, collapse whitespace, trim. Returns false when it does not fit. */
static bool normalize(const char *line, char *out, size_t cap)
{
    size_t len = 0u;
    bool in_space = true;

    if (line == NULL || cap == 0u)
        return false;
    for (; *line != '\0'; ++line) {
        unsigned char c = (unsigned char)*line;

        if (c == '\r' || c == '\n')
            break;
        if (isspace(c)) {
            if (!in_space) {
                if (len + 1u >= cap)
                    return false;
                out[len++] = ' ';
                in_space = true;
            }
            continue;
        }
        if (len + 1u >= cap)
            return false;
        out[len++] = (char)toupper(c);
        in_space = false;
    }
    while (len > 0u && out[len - 1u] == ' ')
        len--;
    out[len] = '\0';
    return true;
}

/* `w` is already normalized (upper case). */
static usb_cmd_kind_t parse_target_norm(const char *w, eczas_usb_mode_t *out)
{
    static const struct {
        const char *word;
        eczas_usb_mode_t mode;
    } words[] = {
        { "MONITOR", USB_MODE_MONITOR }, { "0", USB_MODE_MONITOR },
        { "CLI", USB_MODE_MONITOR },     { "CDC", USB_MODE_MONITOR },
        { "NTP", USB_MODE_NTP },         { "1", USB_MODE_NTP },
        { "TIME", USB_MODE_NTP },        { "CZAS", USB_MODE_NTP },
        { "ZEGAR", USB_MODE_NTP },       { "ZEGAR NTP", USB_MODE_NTP },
        { "ZEGAR_NTP", USB_MODE_NTP },   { "NCM", USB_MODE_NTP },
        { "NMEA", USB_MODE_NTP },        { "TIME_NMEA", USB_MODE_NTP },
    };

    if (strcmp(w, "BOOT") == 0 || strcmp(w, "BOOTLOADER") == 0)
        return USB_CMD_BOOTLOADER;
    for (size_t i = 0u; i < sizeof words / sizeof words[0]; ++i) {
        if (strcmp(w, words[i].word) == 0) {
            if (out != NULL)
                *out = words[i].mode;
            return USB_CMD_SET_MODE;
        }
    }
    return USB_CMD_BAD_MODE;
}

usb_cmd_kind_t usb_mode_parse_target(const char *word, eczas_usb_mode_t *mode_out)
{
    char norm[24];

    if (!normalize(word, norm, sizeof norm) || norm[0] == '\0')
        return USB_CMD_BAD_MODE;
    return parse_target_norm(norm, mode_out);
}

usb_cmd_kind_t usb_mode_parse_cmd(const char *line, eczas_usb_mode_t *mode_out)
{
    char norm[48];
    eczas_usb_mode_t m = USB_MODE_DEFAULT;
    usb_cmd_kind_t k;

    if (!normalize(line, norm, sizeof norm))
        return USB_CMD_NONE;
    if (strcmp(norm, "BOOTLOADER") == 0 || strcmp(norm, "USB BOOT") == 0 ||
        strcmp(norm, "USB BOOTLOADER") == 0)
        return USB_CMD_BOOTLOADER;
    if (strcmp(norm, "USB STATUS") == 0 || strcmp(norm, "USB MODE") == 0 ||
        strcmp(norm, "USB") == 0)
        return USB_CMD_STATUS;
    if (strncmp(norm, "USB MODE ", 9) != 0)
        return USB_CMD_NONE;
    k = parse_target_norm(norm + 9, &m);
    if (k != USB_CMD_SET_MODE)
        return USB_CMD_BAD_MODE;
    if (mode_out != NULL)
        *mode_out = m;
    return USB_CMD_SET_MODE;
}

size_t usb_mode_format_status(char *out, size_t cap, eczas_usb_mode_t mode)
{
    const eczas_usb_mode_info_t *mi = usb_mode_info(mode);
    int n;

    if (out == NULL || cap == 0u)
        return 0u;
    n = snprintf(out, cap, "USB mode=%s pid=0x%04X vid=0x%04X profile=%s cdc=%d ncm=%d ip=%s product=\"%s\"",
                 mi->token, (unsigned)mi->pid, (unsigned)ECZAS_USB_VID, mi->profile,
                 mi->has_cdc ? 1 : 0, mi->has_ncm ? 1 : 0,
                 mi->has_ncm ? ECZAS_USB_NET_IP_STR : "-", mi->product);
    if (n < 0) {
        out[0] = '\0';
        return 0u;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1u;
}

size_t usb_mode_serial(char *out, size_t cap, const uint8_t mac[6], eczas_usb_mode_t mode)
{
    static const uint8_t zero[6];
    const uint8_t *m = mac != NULL ? mac : zero;
    int n;

    if (out == NULL || cap == 0u)
        return 0u;
    n = snprintf(out, cap, "%02X%02X%02X%02X%02X%02X%s", m[0], m[1], m[2], m[3], m[4], m[5],
                 usb_mode_info(mode)->serial_suffix);
    if (n < 0) {
        out[0] = '\0';
        return 0u;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1u;
}

void usb_net_host_mac(const uint8_t dev_mac[6], uint8_t host_mac[6])
{
    memcpy(host_mac, dev_mac, 6u);
    host_mac[0] = (uint8_t)((dev_mac[0] | 0x02u) & 0xFEu);
    if (memcmp(host_mac, dev_mac, 6u) == 0)
        host_mac[5] ^= 0x01u;
}

void usb_net_mac_string(const uint8_t mac[6], char out[13])
{
    static const char hex[] = "0123456789ABCDEF";

    for (unsigned i = 0u; i < 6u; ++i) {
        out[2u * i] = hex[(mac[i] >> 4) & 0x0Fu];
        out[2u * i + 1u] = hex[mac[i] & 0x0Fu];
    }
    out[12] = '\0';
}

void usb_line_init(usb_line_tracker_t *t, bool esptool_reset)
{
    if (t == NULL)
        return;
    memset(t, 0, sizeof *t);
    t->esptool_reset = esptool_reset;
    t->baud = 115200u;
}

usb_line_action_t usb_line_on_coding(usb_line_tracker_t *t, uint32_t baud, uint32_t now_ms)
{
    (void)now_ms;
    if (t != NULL)
        t->baud = baud;
    return USB_LINE_ACT_NONE;
}

usb_line_action_t usb_line_on_state(usb_line_tracker_t *t, bool dtr, bool rts, uint32_t now_ms)
{
    usb_line_action_t act = USB_LINE_ACT_NONE;

    if (t == NULL)
        return act;
    if (t->dtr && !dtr && t->baud == USB_LINE_TOUCH_BAUD)
        act = USB_LINE_ACT_BOOTLOADER;
    if (t->esptool_reset && act == USB_LINE_ACT_NONE) {
        if (!dtr && rts) {
            t->armed = true;
            t->arm_ms = now_ms;
        } else if (dtr && !rts && t->armed) {
            if ((uint32_t)(now_ms - t->arm_ms) <= USB_LINE_ESPTOOL_WIN_MS)
                act = USB_LINE_ACT_BOOTLOADER;
            t->armed = false;
        } else if (!dtr && !rts) {
            t->armed = false;
        }
    }
    t->dtr = dtr;
    t->rts = rts;
    return act;
}
