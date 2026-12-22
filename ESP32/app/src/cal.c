#include "eczas_app/cal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double deg2rad(double d)
{
    return d * (3.14159265358979323846 / 180.0);
}

static char up(char c)
{
    if (c >= 'a' && c <= 'z')
        return (char)(c - 'a' + 'A');
    return c;
}

int eczas_cal_parse_locator(const char *text, double *lat_deg, double *lon_deg)
{
    char c0, c1, c2, c3, c4, c5;
    double lon, lat;
    size_t n;

    if (!text || !lat_deg || !lon_deg)
        return -1;
    n = strlen(text);
    if (n != 4 && n != 6)
        return -1;
    c0 = up(text[0]);
    c1 = up(text[1]);
    c2 = text[2];
    c3 = text[3];
    if (c0 < 'A' || c0 > 'R' || c1 < 'A' || c1 > 'R')
        return -1;
    if (c2 < '0' || c2 > '9' || c3 < '0' || c3 > '9')
        return -1;

    lon = (double)(c0 - 'A') * 20.0 - 180.0;
    lat = (double)(c1 - 'A') * 10.0 - 90.0;
    lon += (double)(c2 - '0') * 2.0;
    lat += (double)(c3 - '0') * 1.0;

    if (n == 6) {
        c4 = up(text[4]);
        c5 = up(text[5]);
        if (c4 < 'A' || c4 > 'X' || c5 < 'A' || c5 > 'X')
            return -1;
        lon += ((double)(c4 - 'A') + 0.5) * (2.0 / 24.0);
        lat += ((double)(c5 - 'A') + 0.5) * (1.0 / 24.0);
    } else {
        lon += 1.0;
        lat += 0.5;
    }

    *lat_deg = lat;
    *lon_deg = lon;
    return 0;
}

int eczas_cal_parse_deg(const char *text, int is_lat, double *deg_out)
{
    char buf[24];
    char *end = NULL;
    double v;
    size_t i, n;
    int dots = 0;

    if (!text || !deg_out)
        return -1;
    n = strlen(text);
    if (n == 0 || n >= sizeof buf)
        return -1;
    for (i = 0; i < n; i++) {
        char c = text[i];
        if (c == ',')
            c = '.';
        if (c == '.') {
            dots++;
            if (dots > 1)
                return -1;
        } else if (c == '-' || c == '+') {
            if (i != 0)
                return -1;
        } else if (c < '0' || c > '9') {
            return -1;
        }
        buf[i] = c;
    }
    buf[n] = 0;
    v = strtod(buf, &end);
    if (end == buf || (end && *end != 0))
        return -1;
    if (is_lat) {
        if (v < -90.0 || v > 90.0)
            return -1;
    } else if (v < -180.0 || v > 180.0) {
        return -1;
    }
    *deg_out = v;
    return 0;
}

double eczas_cal_distance_m(double lat1_deg, double lon1_deg,
                            double lat2_deg, double lon2_deg)
{
    double p1 = deg2rad(lat1_deg);
    double p2 = deg2rad(lat2_deg);
    double dp = deg2rad(lat2_deg - lat1_deg);
    double dl = deg2rad(lon2_deg - lon1_deg);
    double a = sin(dp / 2.0) * sin(dp / 2.0)
        + cos(p1) * cos(p2) * sin(dl / 2.0) * sin(dl / 2.0);
    double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
    return ECZAS_CAL_EARTH_M * c;
}

double eczas_cal_usb_if_nom_hz(double carrier_hz, double tune_hz, double bfo_hz)
{
    double nom;

    if (!isfinite(carrier_hz) || !isfinite(tune_hz) || !isfinite(bfo_hz))
        return 0.0;
    if (!(carrier_hz > 1000.0) || !(tune_hz > 1000.0))
        return 0.0;
    nom = carrier_hz - tune_hz + bfo_hz;
    if (!(nom > 100.0))
        return 0.0;
    return nom;
}

double eczas_cal_si_ppm(double f_if_meas_hz, double f_if_nom_hz,
                        double esp_ppm, double lo_hz)
{
    double f_corr;

    if (!(f_if_meas_hz > 100.0) || !(f_if_nom_hz > 100.0) || !(lo_hz > 1000.0))
        return 0.0;
    if (!isfinite(f_if_meas_hz) || !isfinite(f_if_nom_hz) ||
        !isfinite(esp_ppm) || !isfinite(lo_hz))
        return 0.0;
    /* Fast ESP32 sample clock makes the demodulator read a low IF. */
    f_corr = f_if_meas_hz * (1.0 + esp_ppm * 1.0e-6);
    /* USB: a fast SI LO lowers the beat frequency. */
    return -(f_corr - f_if_nom_hz) / lo_hz * 1.0e6;
}

double eczas_cal_distance_wgs84_m(double lat1_deg, double lon1_deg,
                                  double lat2_deg, double lon2_deg)
{
    const double a = ECZAS_CAL_WGS84_A_M;
    const double f = ECZAS_CAL_WGS84_F;
    const double b = a * (1.0 - f);
    double u1, u2, L, lambda, lambda_prev;
    double sin_sigma, cos_sigma, sigma, sin_alpha, cos2_alpha, cos_2sigma_m;
    double C;
    int iter;

    if (lat1_deg < -90.0 || lat1_deg > 90.0 || lat2_deg < -90.0 || lat2_deg > 90.0)
        return 0.0;
    if (lon1_deg < -180.0 || lon1_deg > 180.0 || lon2_deg < -180.0 || lon2_deg > 180.0)
        return 0.0;
    if (lat1_deg == lat2_deg && lon1_deg == lon2_deg)
        return 0.0;

    u1 = atan((1.0 - f) * tan(deg2rad(lat1_deg)));
    u2 = atan((1.0 - f) * tan(deg2rad(lat2_deg)));
    L = deg2rad(lon2_deg - lon1_deg);
    lambda = L;
    sin_sigma = 0.0;
    cos_sigma = 0.0;
    sigma = 0.0;
    cos2_alpha = 0.0;
    cos_2sigma_m = 0.0;

    for (iter = 0; iter < 50; iter++) {
        double sin_lambda = sin(lambda);
        double cos_lambda = cos(lambda);
        double sin_u1 = sin(u1), cos_u1 = cos(u1);
        double sin_u2 = sin(u2), cos_u2 = cos(u2);
        double t1 = cos_u2 * sin_lambda;
        double t2 = cos_u1 * sin_u2 - sin_u1 * cos_u2 * cos_lambda;

        sin_sigma = sqrt(t1 * t1 + t2 * t2);
        if (sin_sigma == 0.0)
            return 0.0;
        cos_sigma = sin_u1 * sin_u2 + cos_u1 * cos_u2 * cos_lambda;
        sigma = atan2(sin_sigma, cos_sigma);
        sin_alpha = cos_u1 * cos_u2 * sin_lambda / sin_sigma;
        cos2_alpha = 1.0 - sin_alpha * sin_alpha;
        if (cos2_alpha == 0.0)
            cos_2sigma_m = 0.0;
        else
            cos_2sigma_m = cos_sigma - 2.0 * sin_u1 * sin_u2 / cos2_alpha;
        C = f / 16.0 * cos2_alpha * (4.0 + f * (4.0 - 3.0 * cos2_alpha));
        lambda_prev = lambda;
        lambda = L + (1.0 - C) * f * sin_alpha
            * (sigma + C * sin_sigma
               * (cos_2sigma_m + C * cos_sigma
                  * (-1.0 + 2.0 * cos_2sigma_m * cos_2sigma_m)));
        if (fabs(lambda - lambda_prev) < 1.0e-12)
            break;
    }

    {
        double u2s = cos2_alpha * (a * a - b * b) / (b * b);
        double A = 1.0 + u2s / 16384.0
            * (4096.0 + u2s * (-768.0 + u2s * (320.0 - 175.0 * u2s)));
        double B = u2s / 1024.0
            * (256.0 + u2s * (-128.0 + u2s * (74.0 - 47.0 * u2s)));
        double d_sigma = B * sin_sigma
            * (cos_2sigma_m + B / 4.0
               * (cos_sigma * (-1.0 + 2.0 * cos_2sigma_m * cos_2sigma_m)
                  - B / 6.0 * cos_2sigma_m
                  * (-3.0 + 4.0 * sin_sigma * sin_sigma)
                  * (-3.0 + 4.0 * cos_2sigma_m * cos_2sigma_m)));
        return b * A * (sigma - d_sigma);
    }
}

int64_t eczas_cal_prop_delay_ns(double lat_deg, double lon_deg,
                                double refract, int64_t ground_ns)
{
    double dist;
    double ns;

    if (lat_deg < -90.0 || lat_deg > 90.0 || lon_deg < -180.0 || lon_deg > 180.0)
        return 0;
    if (!isfinite(refract) || refract < 1.0 || refract > 1.1)
        return 0;
    dist = eczas_cal_distance_wgs84_m(lat_deg, lon_deg,
                                      ECZAS_CAL_TX_LAT_DEG, ECZAS_CAL_TX_LON_DEG);
    ns = dist / ECZAS_CAL_C_M_PER_S * refract * 1.0e9 + (double)ground_ns;
    if (ns < 0.0)
        ns = 0.0;
    return (int64_t)llround(ns);
}

int64_t eczas_cal_prop_delay_us(double lat_deg, double lon_deg)
{
    int64_t ns = eczas_cal_prop_delay_ns(lat_deg, lon_deg, ECZAS_CAL_REFRACT, 0);

    if (ns <= 0)
        return 0;
    return (ns + 500) / 1000;
}

static int format_nmea(double deg, int width, char *dst, size_t cap, char *hem,
                       char pos, char neg)
{
    double a;
    int d;
    double minutes;
    int n;

    if (!dst || cap < 8 || !hem)
        return -1;
    *hem = (deg < 0.0) ? neg : pos;
    a = fabs(deg);
    d = (int)a;
    minutes = (a - (double)d) * 60.0;
    if (width == 2)
        n = snprintf(dst, cap, "%02d%07.4f", d, minutes);
    else
        n = snprintf(dst, cap, "%03d%07.4f", d, minutes);
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

int eczas_cal_nmea_lat(double lat_deg, char *dst, size_t cap, char *hem)
{
    if (lat_deg < -90.0 || lat_deg > 90.0)
        return -1;
    return format_nmea(lat_deg, 2, dst, cap, hem, 'N', 'S');
}

int eczas_cal_nmea_lon(double lon_deg, char *dst, size_t cap, char *hem)
{
    if (lon_deg < -180.0 || lon_deg > 180.0)
        return -1;
    return format_nmea(lon_deg, 3, dst, cap, hem, 'E', 'W');
}

int eczas_cal_format_locator(double lat_deg, double lon_deg, char *dst, size_t cap)
{
    double lon;
    double lat;
    int f_lon, f_lat, s_lon, s_lat, ss_lon, ss_lat;

    if (!dst || cap < 7)
        return -1;
    if (lat_deg < -90.0 || lat_deg > 90.0 || lon_deg < -180.0 || lon_deg > 180.0)
        return -1;
    lon = lon_deg + 180.0;
    lat = lat_deg + 90.0;
    if (lon >= 360.0)
        lon = 359.999999;
    if (lat >= 180.0)
        lat = 179.999999;
    if (lon < 0.0)
        lon = 0.0;
    if (lat < 0.0)
        lat = 0.0;
    f_lon = (int)(lon / 20.0);
    f_lat = (int)(lat / 10.0);
    lon -= (double)f_lon * 20.0;
    lat -= (double)f_lat * 10.0;
    s_lon = (int)(lon / 2.0);
    s_lat = (int)lat;
    lon -= (double)s_lon * 2.0;
    lat -= (double)s_lat;
    ss_lon = (int)(lon / (2.0 / 24.0));
    ss_lat = (int)(lat / (1.0 / 24.0));
    if (f_lon > 17)
        f_lon = 17;
    if (f_lat > 17)
        f_lat = 17;
    if (s_lon > 9)
        s_lon = 9;
    if (s_lat > 9)
        s_lat = 9;
    if (ss_lon > 23)
        ss_lon = 23;
    if (ss_lat > 23)
        ss_lat = 23;
    dst[0] = (char)('A' + f_lon);
    dst[1] = (char)('A' + f_lat);
    dst[2] = (char)('0' + s_lon);
    dst[3] = (char)('0' + s_lat);
    dst[4] = (char)('A' + ss_lon);
    dst[5] = (char)('A' + ss_lat);
    dst[6] = 0;
    return 0;
}

int eczas_cal_format_lat_edit(double lat_deg, char *dst, size_t cap)
{
    char hem;
    int n;

    if (!dst || cap < 10)
        return -1;
    if (lat_deg < -90.0 || lat_deg > 90.0)
        return -1;
    hem = (lat_deg < 0.0) ? 'S' : 'N';
    n = snprintf(dst, cap, "+%07.4f%c", fabs(lat_deg), hem);
    return (n == 9) ? 0 : -1;
}

int eczas_cal_format_lon_edit(double lon_deg, char *dst, size_t cap)
{
    char hem;
    int n;

    if (!dst || cap < 11)
        return -1;
    if (lon_deg < -180.0 || lon_deg > 180.0)
        return -1;
    hem = (lon_deg < 0.0) ? 'W' : 'E';
    n = snprintf(dst, cap, "+%08.4f%c", fabs(lon_deg), hem);
    return (n == 10) ? 0 : -1;
}

int eczas_cal_format_delay_edit(int64_t delay_us, char *dst, size_t cap)
{
    int n;

    if (!dst || cap < 7)
        return -1;
    if (delay_us < 0)
        delay_us = 0;
    if (delay_us > ECZAS_CAL_DELAY_MAX_US)
        delay_us = ECZAS_CAL_DELAY_MAX_US;
    n = snprintf(dst, cap, "%06ld", (long)delay_us);
    return (n == 6) ? 0 : -1;
}

static const char *charset_for(eczas_cal_edit_kind_t kind, uint8_t cursor,
                               uint8_t len)
{
    (void)len;
    switch (kind) {
    case ECZAS_CAL_EDIT_LOCATOR:
        if (cursor < 2)
            return "ABCDEFGHIJKLMNOPQR";
        if (cursor < 4)
            return "0123456789";
        return "ABCDEFGHIJKLMNOPQRSTUVWX";
    case ECZAS_CAL_EDIT_LAT:
        /* SD.DDDDH  sign, digits, decimal, hemisphere */
        if (cursor == 0)
            return "+-";
        if (cursor == 3)
            return ".,";
        if (cursor == 8)
            return "NS";
        return "0123456789";
    case ECZAS_CAL_EDIT_LON:
        /* SDD.DDDDH */
        if (cursor == 0)
            return "+-";
        if (cursor == 4)
            return ".,";
        if (cursor == 9)
            return "EW";
        return "0123456789";
    case ECZAS_CAL_EDIT_DELAY:
    default:
        return "0123456789";
    }
}

static uint8_t edit_len(eczas_cal_edit_kind_t kind)
{
    switch (kind) {
    case ECZAS_CAL_EDIT_LOCATOR: return 6;
    case ECZAS_CAL_EDIT_LAT:     return 9;
    case ECZAS_CAL_EDIT_LON:     return 10;
    case ECZAS_CAL_EDIT_DELAY:   return 6;
    default:                     return 0;
    }
}

static void fill_default(eczas_cal_edit_t *ed)
{
    memset(ed->text, 0, sizeof ed->text);
    switch (ed->kind) {
    case ECZAS_CAL_EDIT_LOCATOR:
        memcpy(ed->text, "JO92AA", 6);
        break;
    case ECZAS_CAL_EDIT_LAT:
        memcpy(ed->text, "+52.2418N", 9);
        break;
    case ECZAS_CAL_EDIT_LON:
        memcpy(ed->text, "+021.0456E", 10);
        break;
    case ECZAS_CAL_EDIT_DELAY:
    default:
        memcpy(ed->text, "000000", 6);
        break;
    }
    ed->len = edit_len(ed->kind);
    ed->text[ed->len] = 0;
}

void eczas_cal_edit_begin(eczas_cal_edit_t *ed, eczas_cal_edit_kind_t kind,
                          const char *initial)
{
    if (!ed)
        return;
    memset(ed, 0, sizeof *ed);
    ed->kind = kind;
    fill_default(ed);
    if (initial && initial[0]) {
        size_t n = strlen(initial);
        if (n > ed->len)
            n = ed->len;
        memcpy(ed->text, initial, n);
        ed->text[ed->len] = 0;
    }
    ed->cursor = 0;
}

void eczas_cal_edit_rotate(eczas_cal_edit_t *ed, int dir)
{
    const char *set;
    const char *p;
    int n, i, idx;

    if (!ed || dir == 0 || ed->cursor >= ed->len)
        return;
    set = charset_for(ed->kind, ed->cursor, ed->len);
    n = (int)strlen(set);
    if (n <= 0)
        return;
    p = strchr(set, ed->text[ed->cursor]);
    idx = p ? (int)(p - set) : 0;
    i = (idx + (dir > 0 ? 1 : -1) + n * 4) % n;
    ed->text[ed->cursor] = set[i];
}

int eczas_cal_edit_confirm(eczas_cal_edit_t *ed)
{
    if (!ed || ed->len == 0)
        return -1;
    if (ed->cursor + 1u < ed->len) {
        ed->cursor++;
        return 0;
    }
    return 1;
}

int eczas_cal_edit_commit_locator(const eczas_cal_edit_t *ed,
                                  double *lat_deg, double *lon_deg)
{
    if (!ed || ed->kind != ECZAS_CAL_EDIT_LOCATOR)
        return -1;
    return eczas_cal_parse_locator(ed->text, lat_deg, lon_deg);
}

int eczas_cal_edit_commit_deg(const eczas_cal_edit_t *ed, int is_lat,
                              double *deg_out)
{
    char buf[16];
    double v;
    char hem;
    int sign = 1;

    if (!ed || !deg_out)
        return -1;
    if (is_lat && ed->kind != ECZAS_CAL_EDIT_LAT)
        return -1;
    if (!is_lat && ed->kind != ECZAS_CAL_EDIT_LON)
        return -1;
    if (ed->text[0] == '-')
        sign = -1;
    hem = ed->text[ed->len - 1u];
    /* Copy numeric body without sign and hemisphere. */
    memset(buf, 0, sizeof buf);
    memcpy(buf, ed->text + 1, (size_t)(ed->len - 2u));
    if (eczas_cal_parse_deg(buf, is_lat, &v) != 0)
        return -1;
    if (is_lat) {
        if (hem == 'S' || hem == 's')
            sign = -sign;
        else if (hem != 'N' && hem != 'n')
            return -1;
    } else {
        if (hem == 'W' || hem == 'w')
            sign = -sign;
        else if (hem != 'E' && hem != 'e')
            return -1;
    }
    *deg_out = (double)sign * fabs(v);
    return 0;
}

int eczas_cal_edit_commit_delay(const eczas_cal_edit_t *ed, int64_t *delay_us)
{
    char *end = NULL;
    long v;

    if (!ed || !delay_us || ed->kind != ECZAS_CAL_EDIT_DELAY)
        return -1;
    v = strtol(ed->text, &end, 10);
    if (end == ed->text || (end && *end != 0))
        return -1;
    if (v < 0 || v > ECZAS_CAL_DELAY_MAX_US)
        return -1;
    *delay_us = (int64_t)v;
    return 0;
}
