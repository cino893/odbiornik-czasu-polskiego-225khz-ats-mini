#ifndef ECZAS_ATS_SITE_CAL_H
#define ECZAS_ATS_SITE_CAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Site time-calibration blob, stored in its own NVS namespace ("ats_site"),
 * independent of the 24-byte radio prefs v4 in "ats_cfg". Host-buildable:
 * pack/unpack, CLI argument parsers, and apply-auto helpers. */

#define ATS_SITE_MAGIC       0x53495445u /* "SITE" */
#define ATS_SITE_VERSION     2u
#define ATS_SITE_VERSION_V1  1u
#define ATS_SITE_BLOB_V1_SIZE 40u
#define ATS_SITE_NVS_NS      "ats_site"
#define ATS_SITE_NVS_KEY     "cal"
#define ATS_SITE_DEFAULT_LAT 52.24183
#define ATS_SITE_DEFAULT_LON 21.00084

typedef struct {
    double lat_deg;
    double lon_deg;
    int32_t analog_delay_us;
    int32_t prop_delay_us;
    int64_t prop_delay_ns;
    int32_t ground_ns;
    int32_t ground_unc_ns; /* <0 means the ground delay was not measured */
    bool prop_auto;
} ats_site_cal_t;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    double lat_deg;
    double lon_deg;
    int32_t analog_delay_us;
    int32_t prop_delay_us;
    uint8_t prop_auto;
    uint8_t reserved2[3];
    int32_t ground_ns;
    int32_t ground_unc_ns;
    uint32_t crc32;
} ats_site_blob_t;

void ats_site_defaults(ats_site_cal_t *s);
void ats_site_sanitize(ats_site_cal_t *s);
/* If prop_auto, recompute prop_delay_us from lat/lon. */
void ats_site_apply_auto(ats_site_cal_t *s);
bool ats_site_pack(const ats_site_cal_t *s, ats_site_blob_t *out);
bool ats_site_unpack(const void *blob, size_t len, ats_site_cal_t *out);

/* CLI: "52,2418" / "52.2418" / optional leading sign or trailing N/S. */
int ats_site_parse_lat_arg(const char *text, double *lat_deg);
int ats_site_parse_lon_arg(const char *text, double *lon_deg);
/* DELAY <analog_us> [prop_us|AUTO]
 * have_prop: 0 = analog only, 1 = explicit prop, 2 = AUTO. */
int ats_site_parse_delay_arg(const char *text, int32_t *analog_us,
                             int32_t *prop_us, int *have_prop);

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_ATS_SITE_CAL_H */
