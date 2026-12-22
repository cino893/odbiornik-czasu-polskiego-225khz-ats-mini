#include "ats_site_cal.h"
#include "eczas_app/cal.h"

#include <stdio.h>
#include <string.h>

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
