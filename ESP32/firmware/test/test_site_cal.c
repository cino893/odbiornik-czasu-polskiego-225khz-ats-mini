#include "ats_site_cal.h"
#include "eczas_app/cal.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

static uint32_t test_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int b;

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

#define CHECK(cond)                                                               \
    do {                                                                          \
        if (!(cond)) {                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            exit(1);                                                              \
        }                                                                         \
    } while (0)

#include <stdlib.h>

int main(void)
{
    ats_site_cal_t s;
    ats_site_blob_t blob;
    double lat = 0.0, lon = 0.0;
    int32_t analog = 0, prop = 0;
    int have_prop = 0;

    ats_site_defaults(&s);
    CHECK(s.lat_deg > 52.24 && s.lat_deg < 52.25);
    CHECK(s.lon_deg > 21.00 && s.lon_deg < 21.01);
    CHECK(s.analog_delay_us == 0 && s.prop_auto);
    CHECK(s.prop_delay_us == (int32_t)eczas_cal_prop_delay_us(s.lat_deg, s.lon_deg));
    CHECK(s.prop_delay_ns == eczas_cal_prop_delay_ns(s.lat_deg, s.lon_deg, ECZAS_CAL_REFRACT, 0));
    CHECK(s.ground_ns == 0 && s.ground_unc_ns < 0);
    CHECK(s.prop_delay_us > 0);

    CHECK(ats_site_pack(&s, &blob));
    CHECK(blob.magic == ATS_SITE_MAGIC && blob.version == ATS_SITE_VERSION);
    memset(&s, 0, sizeof s);
    CHECK(ats_site_unpack(&blob, sizeof blob, &s));
    CHECK(s.analog_delay_us == 0 && s.prop_auto);
    CHECK(s.prop_delay_us == (int32_t)eczas_cal_prop_delay_us(s.lat_deg, s.lon_deg));

    blob.crc32 ^= 1u;
    CHECK(!ats_site_unpack(&blob, sizeof blob, &s));
    CHECK(!ats_site_unpack(&blob, 24u, &s)); /* radio prefs size is rejected */

    ats_site_defaults(&s);
    s.lat_deg = 52.0 + 0.5 / 24.0;
    s.lon_deg = 18.0 + 1.0 / 24.0;
    s.analog_delay_us = 120;
    s.prop_auto = true;
    ats_site_apply_auto(&s);
    CHECK(s.prop_delay_us == (int32_t)eczas_cal_prop_delay_us(s.lat_deg, s.lon_deg));
    CHECK(ats_site_pack(&s, &blob));
    CHECK(ats_site_unpack(&blob, sizeof blob, &s));
    CHECK(s.prop_auto && s.analog_delay_us == 120);

    s.ground_ns = 2500;
    s.ground_unc_ns = 800;
    ats_site_apply_auto(&s);
    CHECK(s.prop_delay_ns == eczas_cal_prop_delay_ns(s.lat_deg, s.lon_deg,
                                                     ECZAS_CAL_REFRACT, 2500));
    CHECK(ats_site_pack(&s, &blob));
    CHECK(blob.version == ATS_SITE_VERSION);
    CHECK(ats_site_unpack(&blob, sizeof blob, &s));
    CHECK(s.ground_ns == 2500 && s.ground_unc_ns == 800);

    /* A version-1 blob is 40 bytes and has no ground-delay fields.
     * Auto sites recompute the WGS-84 delay. Manual sites keep the stored
     * microsecond delay and report it in nanoseconds.
     */
    {
        uint8_t v1[ATS_SITE_BLOB_V1_SIZE];
        uint32_t crc;
        int32_t analog_v1 = 40;
        int32_t prop_v1 = 700;
        uint8_t auto_v1 = 1;
        double lat_v1 = ATS_SITE_DEFAULT_LAT;
        double lon_v1 = ATS_SITE_DEFAULT_LON;

        memset(v1, 0, sizeof v1);
        memcpy(v1 + 0, &(uint32_t){ATS_SITE_MAGIC}, 4);
        memcpy(v1 + 4, &(uint16_t){ATS_SITE_VERSION_V1}, 2);
        memcpy(v1 + 8, &lat_v1, sizeof lat_v1);
        memcpy(v1 + 16, &lon_v1, sizeof lon_v1);
        memcpy(v1 + 24, &analog_v1, sizeof analog_v1);
        memcpy(v1 + 28, &prop_v1, sizeof prop_v1);
        v1[32] = auto_v1;
        crc = test_crc32(v1, 36u);
        memcpy(v1 + 36, &crc, sizeof crc);
        memset(&s, 0, sizeof s);
        CHECK(ats_site_unpack(v1, sizeof v1, &s));
        CHECK(s.prop_auto && s.analog_delay_us == 40);
        CHECK(s.ground_ns == 0 && s.ground_unc_ns < 0);
        CHECK(s.prop_delay_ns == eczas_cal_prop_delay_ns(lat_v1, lon_v1,
                                                         ECZAS_CAL_REFRACT, 0));

        auto_v1 = 0;
        v1[32] = auto_v1;
        crc = test_crc32(v1, 36u);
        memcpy(v1 + 36, &crc, sizeof crc);
        memset(&s, 0, sizeof s);
        CHECK(ats_site_unpack(v1, sizeof v1, &s));
        CHECK(!s.prop_auto && s.prop_delay_us == 700);
        CHECK(s.prop_delay_ns == 700000);
        v1[36] ^= 1u;
        CHECK(!ats_site_unpack(v1, sizeof v1, &s));
    }

    CHECK(ats_site_parse_lat_arg("52,2418", &lat) == 0);
    CHECK(lat > 52.2417 && lat < 52.2419);
    CHECK(ats_site_parse_lat_arg("52.2418", &lat) == 0);
    CHECK(ats_site_parse_lat_arg("52.2418N", &lat) == 0);
    CHECK(ats_site_parse_lat_arg("-33.8", &lat) == 0 && lat < 0.0);
    CHECK(ats_site_parse_lat_arg("91", &lat) != 0);
    CHECK(ats_site_parse_lon_arg("21,0456", &lon) == 0);
    CHECK(lon > 21.0455 && lon < 21.0457);
    CHECK(ats_site_parse_lon_arg("21.0456W", &lon) == 0 && lon < 0.0);
    CHECK(ats_site_parse_lon_arg("181", &lon) != 0);

    CHECK(ats_site_parse_delay_arg("100", &analog, &prop, &have_prop) == 0);
    CHECK(analog == 100 && have_prop == 0);
    CHECK(ats_site_parse_delay_arg("100 700", &analog, &prop, &have_prop) == 0);
    CHECK(analog == 100 && prop == 700 && have_prop == 1);
    CHECK(ats_site_parse_delay_arg("50 AUTO", &analog, &prop, &have_prop) == 0);
    CHECK(analog == 50 && have_prop == 2);
    CHECK(ats_site_parse_delay_arg("200001", &analog, &prop, &have_prop) != 0);
    CHECK(ats_site_parse_delay_arg("AUTO", &analog, &prop, &have_prop) != 0);

    printf("test_site_cal: ALL PASSED\n");
    return 0;
}
