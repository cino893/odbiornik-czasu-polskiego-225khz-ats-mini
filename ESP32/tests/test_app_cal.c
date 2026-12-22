#include "check.h"

#include "eczas_app/cal.h"

#include <math.h>
#include <string.h>

int main(void)
{
    double lat = 0.0, lon = 0.0, deg = 0.0;
    char nmea[16];
    char hem = 0;
    eczas_cal_edit_t ed;
    int64_t delay = 0;
    int i;

    CHECK(eczas_cal_parse_locator("JO92", &lat, &lon) == 0);
    CHECK_NEAR(lat, 52.5, 1e-9);
    CHECK_NEAR(lon, 19.0, 1e-9);

    CHECK(eczas_cal_parse_locator("jo92aa", &lat, &lon) == 0);
    CHECK_NEAR(lat, 52.0 + 0.5 / 24.0, 1e-9);
    CHECK_NEAR(lon, 18.0 + 1.0 / 24.0, 1e-9);

    CHECK(eczas_cal_parse_locator("JO9", &lat, &lon) != 0);
    CHECK(eczas_cal_parse_locator("ZZ00", &lat, &lon) != 0);
    CHECK(eczas_cal_parse_locator("JO92YY", &lat, &lon) != 0);

    CHECK(eczas_cal_parse_deg("52.2418", 1, &deg) == 0);
    CHECK_NEAR(deg, 52.2418, 1e-9);
    CHECK(eczas_cal_parse_deg("52,2418", 1, &deg) == 0);
    CHECK_NEAR(deg, 52.2418, 1e-9);
    CHECK(eczas_cal_parse_deg("-21,5", 0, &deg) == 0);
    CHECK_NEAR(deg, -21.5, 1e-9);
    CHECK(eczas_cal_parse_deg("91", 1, &deg) != 0);
    CHECK(eczas_cal_parse_deg("181", 0, &deg) != 0);
    CHECK(eczas_cal_parse_deg("52.24.18", 1, &deg) != 0);
    CHECK(eczas_cal_parse_deg("52,24,18", 1, &deg) != 0);

    CHECK(eczas_cal_nmea_lat(52.24183, nmea, sizeof nmea, &hem) == 0);
    CHECK(hem == 'N');
    CHECK(strcmp(nmea, "5214.5098") == 0);
    CHECK(eczas_cal_nmea_lon(21.00084, nmea, sizeof nmea, &hem) == 0);
    CHECK(hem == 'E');
    CHECK(strcmp(nmea, "02100.0504") == 0);

    delay = eczas_cal_prop_delay_us(52.24183, 21.00084);
    CHECK(delay > 500 && delay < 900);
    CHECK(eczas_cal_prop_delay_us(ECZAS_CAL_TX_LAT_DEG, ECZAS_CAL_TX_LON_DEG) == 0);
    CHECK(eczas_cal_distance_m(52.0, 21.0, 52.0, 21.0) < 1.0);

    eczas_cal_edit_begin(&ed, ECZAS_CAL_EDIT_LOCATOR, "JO92AA");
    CHECK(ed.cursor == 0);
    CHECK(strcmp(ed.text, "JO92AA") == 0);
    eczas_cal_edit_rotate(&ed, 1);
    CHECK(ed.text[0] == 'K');
    eczas_cal_edit_rotate(&ed, -1);
    CHECK(ed.text[0] == 'J');
    for (i = 0; i < 5; i++)
        CHECK(eczas_cal_edit_confirm(&ed) == 0);
    CHECK(eczas_cal_edit_confirm(&ed) == 1);
    CHECK(eczas_cal_edit_commit_locator(&ed, &lat, &lon) == 0);
    CHECK_NEAR(lat, 52.0 + 0.5 / 24.0, 1e-9);

    eczas_cal_edit_begin(&ed, ECZAS_CAL_EDIT_LAT, "+52.2418N");
    CHECK(ed.text[3] == '.');
    ed.cursor = 3;
    eczas_cal_edit_rotate(&ed, 1);
    CHECK(ed.text[3] == ',');
    CHECK(eczas_cal_edit_commit_deg(&ed, 1, &deg) == 0);
    CHECK_NEAR(deg, 52.2418, 1e-6);

    eczas_cal_edit_begin(&ed, ECZAS_CAL_EDIT_LON, "+021.0456E");
    CHECK(eczas_cal_edit_commit_deg(&ed, 0, &deg) == 0);
    CHECK_NEAR(deg, 21.0456, 1e-6);
    ed.text[9] = 'W';
    CHECK(eczas_cal_edit_commit_deg(&ed, 0, &deg) == 0);
    CHECK_NEAR(deg, -21.0456, 1e-6);

    eczas_cal_edit_begin(&ed, ECZAS_CAL_EDIT_DELAY, "001250");
    CHECK(eczas_cal_edit_commit_delay(&ed, &delay) == 0);
    CHECK_EQ_INT(delay, 1250);
    memcpy(ed.text, "200001", 6);
    CHECK(eczas_cal_edit_commit_delay(&ed, &delay) != 0);

    return check_summary("app_cal");
}
