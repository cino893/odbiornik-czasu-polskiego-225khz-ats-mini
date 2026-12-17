#include "usb_mode_proto.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const eczas_usb_mode_info_t USB_MODES[USB_MODE_COUNT] = {
    { USB_MODE_MONITOR, "monitor", "MONITOR", "Monitor",   "PCSK-225 Monitor",
      "CDC-ACM", "",    ECZAS_USB_PID_MONITOR, true,  false, false, false },
    { USB_MODE_NTP,     "ntp",     "NTP",     "Zegar NTP", "PCSK-225 Zegar NTP",
      "CDC-NCM", "NCM", ECZAS_USB_PID_NTP,     false, true,  false, false },
    { USB_MODE_CUSTOM,  "custom",  "CUSTOM",  "Własny",    "PCSK-225 Wlasny",
      "CUSTOM",  "K",   ECZAS_USB_PID_CUSTOM,  false, false, false, false },
};

/* Własny interface layouts, indexed by the (sanitized) function mask 1..6. */
static const eczas_usb_mode_info_t USB_CUSTOM_MODES[USB_CUST_ALL] = {
    { USB_MODE_CUSTOM, "custom", "CUSTOM", "Własny", "PCSK-225 Wlasny",
      "CUSTOM",        "K",  ECZAS_USB_PID_CUSTOM, false, false, false, false },
    { USB_MODE_CUSTOM, "custom", "CUSTOM", "Własny", "PCSK-225 Wlasny NTP",
      "CDC-NCM",       "K1", ECZAS_USB_PID_CUSTOM, false, true,  false, false },
    { USB_MODE_CUSTOM, "custom", "CUSTOM", "Własny", "PCSK-225 Wlasny Radio",
      "UAC1",          "K2", ECZAS_USB_PID_CUSTOM, false, false, true,  false },
    { USB_MODE_CUSTOM, "custom", "CUSTOM", "Własny", "PCSK-225 Wlasny NTP+Radio",
      "NCM+UAC1",      "K3", ECZAS_USB_PID_CUSTOM, false, true,  true,  false },
    { USB_MODE_CUSTOM, "custom", "CUSTOM", "Własny", "PCSK-225 Wlasny NMEA",
      "CDC-ACM-NMEA",  "K4", ECZAS_USB_PID_CUSTOM, true,  false, false, true  },
    { USB_MODE_CUSTOM, "custom", "CUSTOM", "Własny", "PCSK-225 Wlasny NTP+NMEA",
      "NCM+CDC-NMEA",  "K5", ECZAS_USB_PID_CUSTOM, true,  true,  false, true  },
    { USB_MODE_CUSTOM, "custom", "CUSTOM", "Własny", "PCSK-225 Wlasny Radio+NMEA",
      "UAC1+CDC-NMEA", "K6", ECZAS_USB_PID_CUSTOM, true,  false, true,  true  },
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
    case 1: /* v3.0 Zegar NTP / v2.2 Czas (NMEA) */
    case 3: /* v2.2 Radio+Czas composite */
        return USB_MODE_NTP;
    case 2: /* v3.1 Własny / v2.2 Radio (UAC1) */
        return USB_MODE_CUSTOM;
    case 0:
    default:
        return USB_MODE_MONITOR;
    }
}

const eczas_usb_mode_info_t *usb_mode_info(eczas_usb_mode_t mode)
{
    return &USB_MODES[usb_mode_sanitize((int)mode)];
}

const eczas_usb_mode_info_t *usb_mode_resolve(eczas_usb_mode_t mode, int custom_mask)
{
    eczas_usb_mode_t m = usb_mode_sanitize((int)mode);

    if (m != USB_MODE_CUSTOM)
        return &USB_MODES[m];
    return &USB_CUSTOM_MODES[usb_custom_sanitize(custom_mask)];
}

unsigned usb_custom_in_eps(int mask)
{
    unsigned n = 0u;

    if (((unsigned)mask & USB_CUST_NTP) != 0u)
        n += 2u; /* NCM notification + bulk data IN */
    if (((unsigned)mask & USB_CUST_AUDIO) != 0u)
        n += 1u; /* UAC1 isochronous IN */
    if (((unsigned)mask & USB_CUST_NMEA) != 0u)
        n += 2u; /* CDC-ACM notification + bulk data IN */
    return n;
}

bool usb_custom_mask_valid(int mask)
{
    return mask > 0 && ((unsigned)mask & ~USB_CUST_ALL) == 0u &&
           ((unsigned)mask & USB_CUST_CONTROL) != 0u &&
           usb_custom_in_eps(mask) <= ECZAS_USB_EP_IN_MAX;
}

uint8_t usb_custom_sanitize(int mask)
{
    unsigned m = (unsigned)mask;

    if (usb_custom_mask_valid(mask))
        return (uint8_t)mask;
    if (mask <= 0 || (m & ~USB_CUST_ALL) != 0u)
        return (uint8_t)USB_CUST_FALLBACK;
    if (usb_custom_in_eps((int)m) > ECZAS_USB_EP_IN_MAX)
        m &= ~USB_CUST_NMEA;
    if ((m & USB_CUST_CONTROL) == 0u)
        m |= USB_CUST_NTP;
    return (uint8_t)m;
}

uint8_t usb_custom_set(int mask, uint8_t bit, bool on)
{
    unsigned cur = usb_custom_sanitize(mask);
    unsigned b = (unsigned)bit & USB_CUST_ALL;
    unsigned next;

    if (b == 0u || (b & (b - 1u)) != 0u)
        return (uint8_t)cur;
    if (!on) {
        next = cur & ~b;
        return usb_custom_mask_valid((int)next) ? (uint8_t)next : (uint8_t)cur;
    }
    next = cur | b;
    if (!usb_custom_mask_valid((int)next))
        next &= (b == USB_CUST_NMEA) ? ~USB_CUST_NTP : ~USB_CUST_NMEA;
    return usb_custom_sanitize((int)next);
}

size_t usb_custom_format(char *out, size_t cap, int mask)
{
    static const struct {
        unsigned bit;
        const char *name;
    } names[] = { { USB_CUST_NTP, "NTP" }, { USB_CUST_AUDIO, "Radio" }, { USB_CUST_NMEA, "NMEA" } };
    size_t len = 0u;

    if (out == NULL || cap == 0u)
        return 0u;
    out[0] = '\0';
    for (size_t i = 0u; i < sizeof names / sizeof names[0]; ++i) {
        int n;

        if (((unsigned)mask & names[i].bit) == 0u)
            continue;
        n = snprintf(out + len, cap - len, "%s%s", len > 0u ? "+" : "", names[i].name);
        if (n < 0 || (size_t)n >= cap - len) {
            out[cap - 1u] = '\0';
            return cap - 1u;
        }
        len += (size_t)n;
    }
    if (len == 0u) {
        (void)snprintf(out, cap, "-");
        len = strlen(out);
    }
    return len;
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

static int func_bit(const char *w)
{
    static const struct {
        const char *word;
        unsigned bit;
    } words[] = {
        { "NTP", USB_CUST_NTP },     { "WWW", USB_CUST_NTP },     { "NCM", USB_CUST_NTP },
        { "NET", USB_CUST_NTP },     { "HTTP", USB_CUST_NTP },
        { "AUDIO", USB_CUST_AUDIO }, { "RADIO", USB_CUST_AUDIO }, { "UAC", USB_CUST_AUDIO },
        { "UAC1", USB_CUST_AUDIO },  { "MIC", USB_CUST_AUDIO },
        { "NMEA", USB_CUST_NMEA },   { "CZAS", USB_CUST_NMEA },   { "TIME", USB_CUST_NMEA },
        { "COM", USB_CUST_NMEA },    { "GPS", USB_CUST_NMEA },
    };

    for (size_t i = 0u; i < sizeof words / sizeof words[0]; ++i) {
        if (strcmp(w, words[i].word) == 0)
            return (int)words[i].bit;
    }
    return 0;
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
        { "CUSTOM", USB_MODE_CUSTOM },   { "2", USB_MODE_CUSTOM },
        { "WLASNY", USB_MODE_CUSTOM },   { "OWN", USB_MODE_CUSTOM },
        { "USER", USB_MODE_CUSTOM },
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

/* `norm` is already normalized (upper case, single spaces). */
static bool parse_list_norm(const char *norm, uint8_t *mask_out)
{
    char word[12];
    size_t wl = 0u;
    unsigned mask = 0u;
    bool digits = true;

    if (norm[0] == '\0')
        return false;
    for (const char *p = norm; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9')
            digits = false;
    }
    if (digits) {
        long v = strtol(norm, NULL, 10);

        if (strlen(norm) > 2u || !usb_custom_mask_valid((int)v))
            return false;
        if (mask_out != NULL)
            *mask_out = (uint8_t)v;
        return true;
    }
    for (const char *p = norm;; ++p) {
        if (*p == ' ' || *p == '+' || *p == ',' || *p == '\0') {
            if (wl > 0u) {
                int b;

                word[wl] = '\0';
                b = func_bit(word);
                if (b == 0)
                    return false;
                mask |= (unsigned)b;
                wl = 0u;
            }
            if (*p == '\0')
                break;
            continue;
        }
        if (wl + 1u >= sizeof word)
            return false;
        word[wl++] = *p;
    }
    if (!usb_custom_mask_valid((int)mask))
        return false;
    if (mask_out != NULL)
        *mask_out = (uint8_t)mask;
    return true;
}

bool usb_custom_parse_list(const char *text, uint8_t *mask_out)
{
    char norm[48];

    if (!normalize(text, norm, sizeof norm))
        return false;
    return parse_list_norm(norm, mask_out);
}

usb_cmd_kind_t usb_mode_parse_cmd(const char *line, eczas_usb_mode_t *mode_out, uint8_t *mask_out)
{
    char norm[64];
    eczas_usb_mode_t m = USB_MODE_DEFAULT;
    usb_cmd_kind_t k;

    if (!normalize(line, norm, sizeof norm))
        return USB_CMD_NONE;
    if (strcmp(norm, "BOOTLOADER") == 0 || strcmp(norm, "USB BOOT") == 0 ||
        strcmp(norm, "USB BOOTLOADER") == 0)
        return USB_CMD_BOOTLOADER;
    if (strcmp(norm, "USB STATUS") == 0 || strcmp(norm, "USB MODE") == 0 ||
        strcmp(norm, "USB") == 0 || strcmp(norm, "USB CUSTOM") == 0)
        return USB_CMD_STATUS;
    if (strncmp(norm, "USB CUSTOM ", 11) == 0) {
        const char *arg = norm + 11;
        uint8_t mask = 0u;

        if (strncmp(arg, "MASK ", 5) == 0)
            arg += 5;
        if (!parse_list_norm(arg, &mask))
            return USB_CMD_BAD_CUSTOM;
        if (mode_out != NULL)
            *mode_out = USB_MODE_CUSTOM;
        if (mask_out != NULL)
            *mask_out = mask;
        return USB_CMD_SET_CUSTOM;
    }
    if (strncmp(norm, "USB MODE ", 9) != 0)
        return USB_CMD_NONE;
    k = parse_target_norm(norm + 9, &m);
    if (k != USB_CMD_SET_MODE)
        return USB_CMD_BAD_MODE;
    if (mode_out != NULL)
        *mode_out = m;
    return USB_CMD_SET_MODE;
}

size_t usb_mode_format_status(char *out, size_t cap, eczas_usb_mode_t mode, int custom_mask)
{
    const eczas_usb_mode_info_t *mi = usb_mode_resolve(mode, custom_mask);
    int n;

    if (out == NULL || cap == 0u)
        return 0u;
    n = snprintf(out, cap,
                 "USB mode=%s pid=0x%04X vid=0x%04X profile=%s cdc=%d ncm=%d uac=%d nmea=%d mask=%u ip=%s product=\"%s\"",
                 mi->token, (unsigned)mi->pid, (unsigned)ECZAS_USB_VID, mi->profile,
                 mi->has_cdc ? 1 : 0, mi->has_ncm ? 1 : 0, mi->has_uac ? 1 : 0, mi->cdc_is_nmea ? 1 : 0,
                 (unsigned)usb_custom_sanitize(custom_mask),
                 mi->has_ncm ? ECZAS_USB_NET_IP_STR : "-", mi->product);
    if (n < 0) {
        out[0] = '\0';
        return 0u;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1u;
}

size_t usb_mode_serial(char *out, size_t cap, const uint8_t mac[6], eczas_usb_mode_t mode, int custom_mask)
{
    static const uint8_t zero[6];
    const uint8_t *m = mac != NULL ? mac : zero;
    int n;

    if (out == NULL || cap == 0u)
        return 0u;
    n = snprintf(out, cap, "%02X%02X%02X%02X%02X%02X%s", m[0], m[1], m[2], m[3], m[4], m[5],
                 usb_mode_resolve(mode, custom_mask)->serial_suffix);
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

static const char *nmea_field(const char *s, const char *end, unsigned idx, size_t *len)
{
    unsigned f = 0u;
    const char *start = s;

    for (const char *p = s; p < end; ++p) {
        if (*p == ',' || *p == '*' || *p == '\r' || *p == '\n') {
            if (f == idx) {
                *len = (size_t)(p - start);
                return start;
            }
            if (*p != ',')
                return NULL;
            f++;
            start = p + 1;
        }
    }
    if (f == idx) {
        *len = (size_t)(end - start);
        return start;
    }
    return NULL;
}

static bool all_digits(const char *s, size_t n)
{
    for (size_t i = 0u; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9')
            return false;
    }
    return true;
}

size_t usb_nmea_zda_from_rmc(const char *rmc, size_t rmc_len, char *out, size_t cap)
{
    const char *end;
    const char *tm;
    const char *st;
    const char *dt;
    size_t tm_n = 0u;
    size_t st_n = 0u;
    size_t dt_n = 0u;
    char body[48];
    uint8_t cs = 0u;
    int n;

    if (rmc == NULL || out == NULL || cap == 0u || rmc_len < 7u)
        return 0u;
    if (strncmp(rmc, "$GPRMC,", 7) != 0)
        return 0u;
    end = rmc + rmc_len;
    tm = nmea_field(rmc + 7, end, 0u, &tm_n);
    st = nmea_field(rmc + 7, end, 1u, &st_n);
    dt = nmea_field(rmc + 7, end, 8u, &dt_n);
    if (tm == NULL || st == NULL || dt == NULL)
        return 0u;
    if (st_n != 1u || st[0] != 'A' || tm_n < 6u || dt_n != 6u)
        return 0u;
    if (!all_digits(tm, 6u) || !all_digits(dt, 6u))
        return 0u;
    n = snprintf(body, sizeof body, "GPZDA,%.6s.00,%.2s,%.2s,20%.2s,00,00", tm, dt, dt + 2, dt + 4);
    if (n < 0 || (size_t)n >= sizeof body)
        return 0u;
    for (const char *p = body; *p != '\0'; ++p)
        cs = (uint8_t)(cs ^ (uint8_t)*p);
    n = snprintf(out, cap, "$%s*%02X\r\n", body, (unsigned)cs);
    if (n < 0 || (size_t)n >= cap) {
        out[0] = '\0';
        return 0u;
    }
    return (size_t)n;
}
