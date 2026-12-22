#include "ats_site_cal.h"

#include "eczas_app/cal.h"

#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(offsetof(ats_site_blob_t, crc32) == 44u, "ats_site_blob_t crc32 offset");
_Static_assert(sizeof(ats_site_blob_t) == 48u, "ats_site_blob_t size");

static uint32_t site_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int b;

    if (data == NULL) {
        return 0u;
    }
    for (i = 0u; i < len; ++i) {
        crc ^= (uint32_t)data[i];
        for (b = 0; b < 8; ++b) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }
    return ~crc;
}

void ats_site_defaults(ats_site_cal_t *s)
{
    if (s == NULL) {
        return;
    }
    memset(s, 0, sizeof(*s));
    s->lat_deg = ATS_SITE_DEFAULT_LAT;
    s->lon_deg = ATS_SITE_DEFAULT_LON;
    s->analog_delay_us = 0;
    s->prop_delay_us = 0;
    s->prop_delay_ns = 0;
    s->ground_ns = 0;
    s->ground_unc_ns = -1;
    s->prop_auto = true;
    ats_site_apply_auto(s);
}

void ats_site_sanitize(ats_site_cal_t *s)
{
    if (s == NULL) {
        return;
    }
    if (s->lat_deg < -90.0 || s->lat_deg > 90.0) {
        s->lat_deg = ATS_SITE_DEFAULT_LAT;
    }
    if (s->lon_deg < -180.0 || s->lon_deg > 180.0) {
        s->lon_deg = ATS_SITE_DEFAULT_LON;
    }
    if (s->analog_delay_us < 0) {
        s->analog_delay_us = 0;
    }
    if (s->analog_delay_us > ECZAS_CAL_DELAY_MAX_US) {
        s->analog_delay_us = ECZAS_CAL_DELAY_MAX_US;
    }
    if (s->prop_delay_us < 0) {
        s->prop_delay_us = 0;
    }
    if (s->prop_delay_us > ECZAS_CAL_DELAY_MAX_US) {
        s->prop_delay_us = ECZAS_CAL_DELAY_MAX_US;
    }
    if (s->ground_ns < 0) {
        s->ground_ns = 0;
    }
    if (s->ground_ns > ECZAS_CAL_DELAY_MAX_US * 1000) {
        s->ground_ns = (int32_t)(ECZAS_CAL_DELAY_MAX_US * 1000);
    }
    if (s->ground_unc_ns < -1) {
        s->ground_unc_ns = -1;
    }
}

void ats_site_apply_auto(ats_site_cal_t *s)
{
    int64_t us;

    if (s == NULL) {
        return;
    }
    ats_site_sanitize(s);
    if (!s->prop_auto) {
        s->prop_delay_ns = (int64_t)s->prop_delay_us * 1000;
        return;
    }
    s->prop_delay_ns = eczas_cal_prop_delay_ns(s->lat_deg, s->lon_deg,
                                               ECZAS_CAL_REFRACT, s->ground_ns);
    us = (s->prop_delay_ns + 500) / 1000;
    if (us < 0) {
        us = 0;
    }
    if (us > ECZAS_CAL_DELAY_MAX_US) {
        us = ECZAS_CAL_DELAY_MAX_US;
        s->prop_delay_ns = us * 1000;
    }
    s->prop_delay_us = (int32_t)us;
}

bool ats_site_pack(const ats_site_cal_t *s, ats_site_blob_t *out)
{
    ats_site_cal_t tmp;

    if (s == NULL || out == NULL) {
        return false;
    }
    tmp = *s;
    ats_site_apply_auto(&tmp);
    memset(out, 0, sizeof(*out));
    out->magic = ATS_SITE_MAGIC;
    out->version = ATS_SITE_VERSION;
    out->lat_deg = tmp.lat_deg;
    out->lon_deg = tmp.lon_deg;
    out->analog_delay_us = tmp.analog_delay_us;
    out->prop_delay_us = tmp.prop_delay_us;
    out->prop_auto = tmp.prop_auto ? 1u : 0u;
    out->ground_ns = tmp.ground_ns;
    out->ground_unc_ns = tmp.ground_unc_ns;
    out->crc32 = site_crc32((const uint8_t *)out, offsetof(ats_site_blob_t, crc32));
    return true;
}

bool ats_site_unpack(const void *blob, size_t len, ats_site_cal_t *out)
{
    ats_site_blob_t b;
    uint16_t version;
    uint32_t crc_stored;
    size_t crc_off;

    if (blob == NULL || out == NULL) {
        return false;
    }
    if (len == ATS_SITE_BLOB_V1_SIZE) {
        memset(&b, 0, sizeof b);
        memcpy(&b, blob, ATS_SITE_BLOB_V1_SIZE);
        version = b.version;
        crc_off = 36u;
        memcpy(&crc_stored, (const uint8_t *)blob + crc_off, sizeof crc_stored);
        if (b.magic != ATS_SITE_MAGIC || version != ATS_SITE_VERSION_V1) {
            return false;
        }
        if (crc_stored != site_crc32((const uint8_t *)blob, crc_off)) {
            return false;
        }
        out->lat_deg = b.lat_deg;
        out->lon_deg = b.lon_deg;
        out->analog_delay_us = b.analog_delay_us;
        out->prop_delay_us = b.prop_delay_us;
        out->prop_auto = (b.prop_auto != 0u);
        out->ground_ns = 0;
        out->ground_unc_ns = -1;
        ats_site_apply_auto(out);
        return true;
    }
    if (len != sizeof(ats_site_blob_t)) {
        return false;
    }
    memcpy(&b, blob, sizeof(b));
    if (b.magic != ATS_SITE_MAGIC || b.version != ATS_SITE_VERSION) {
        return false;
    }
    if (b.crc32 != site_crc32((const uint8_t *)&b, offsetof(ats_site_blob_t, crc32))) {
        return false;
    }
    out->lat_deg = b.lat_deg;
    out->lon_deg = b.lon_deg;
    out->analog_delay_us = b.analog_delay_us;
    out->prop_delay_us = b.prop_delay_us;
    out->prop_auto = (b.prop_auto != 0u);
    out->ground_ns = b.ground_ns;
    out->ground_unc_ns = b.ground_unc_ns;
    ats_site_apply_auto(out);
    return true;
}

static const char *skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    return p;
}

static int parse_deg_arg(const char *text, int is_lat, double *deg_out)
{
    char buf[24];
    size_t n = 0u;
    char hem = 0;
    double v;
    const char *p;

    if (text == NULL || deg_out == NULL) {
        return -1;
    }
    p = skip_ws(text);
    while (*p != '\0' && *p != '\r' && *p != '\n' && !isspace((unsigned char)*p)) {
        if (n + 1u >= sizeof buf) {
            return -1;
        }
        buf[n++] = *p++;
    }
    buf[n] = 0;
    p = skip_ws(p);
    if (*p != '\0' && *p != '\r' && *p != '\n') {
        return -1;
    }
    if (n == 0u) {
        return -1;
    }
    hem = buf[n - 1u];
    if (hem == 'N' || hem == 'n' || hem == 'S' || hem == 's' ||
        hem == 'E' || hem == 'e' || hem == 'W' || hem == 'w') {
        buf[n - 1u] = 0;
        n--;
    } else {
        hem = 0;
    }
    if (eczas_cal_parse_deg(buf, is_lat, &v) != 0) {
        return -1;
    }
    if (hem != 0) {
        if (is_lat) {
            if (hem == 'S' || hem == 's') {
                v = -fabs(v);
            } else if (hem == 'N' || hem == 'n') {
                v = fabs(v);
            } else {
                return -1;
            }
        } else {
            if (hem == 'W' || hem == 'w') {
                v = -fabs(v);
            } else if (hem == 'E' || hem == 'e') {
                v = fabs(v);
            } else {
                return -1;
            }
        }
    }
    *deg_out = v;
    return 0;
}

int ats_site_parse_lat_arg(const char *text, double *lat_deg)
{
    return parse_deg_arg(text, 1, lat_deg);
}

int ats_site_parse_lon_arg(const char *text, double *lon_deg)
{
    return parse_deg_arg(text, 0, lon_deg);
}

static int ci_eq(const char *s, const char *want)
{
    while (*want) {
        if (toupper((unsigned char)*s) != toupper((unsigned char)*want)) {
            return 0;
        }
        ++s;
        ++want;
    }
    return *s == '\0' || *s == '\r' || *s == '\n' || isspace((unsigned char)*s);
}

int ats_site_parse_delay_arg(const char *text, int32_t *analog_us,
                             int32_t *prop_us, int *have_prop)
{
    char *end = NULL;
    long analog;
    const char *p;

    if (text == NULL || analog_us == NULL || prop_us == NULL || have_prop == NULL) {
        return -1;
    }
    p = skip_ws(text);
    analog = strtol(p, &end, 10);
    if (end == p || analog < 0 || analog > ECZAS_CAL_DELAY_MAX_US) {
        return -1;
    }
    p = skip_ws(end);
    *analog_us = (int32_t)analog;
    *have_prop = 0;
    *prop_us = 0;
    if (*p == '\0' || *p == '\r' || *p == '\n') {
        return 0;
    }
    if (ci_eq(p, "AUTO")) {
        *have_prop = 2;
        return 0;
    }
    {
        long prop = strtol(p, &end, 10);
        if (end == p || prop < 0 || prop > ECZAS_CAL_DELAY_MAX_US) {
            return -1;
        }
        p = skip_ws(end);
        if (*p != '\0' && *p != '\r' && *p != '\n') {
            return -1;
        }
        *prop_us = (int32_t)prop;
        *have_prop = 1;
    }
    return 0;
}
