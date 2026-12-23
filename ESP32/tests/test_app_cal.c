#include "check.h"

#include "eczas_app/app.h"
#include "eczas_app/cal.h"
#include "hal_host.h"

#include "eczas/frame.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

int main(void)
{
    double lat = 0.0, lon = 0.0, deg = 0.0;
    char nmea[16];
    char hem = 0;
    eczas_cal_edit_t ed;
    int64_t delay = 0;
    int i;

    CHECK_NEAR(eczas_cal_si_ppm(988.70, 988.70, 0.0, 224000.0), 0.0, 1e-9);
    CHECK_NEAR(eczas_cal_si_ppm(993.70, 988.70, 0.0, 224000.0), -5.0 / 224000.0 * 1.0e6, 1e-6);
    CHECK_NEAR(eczas_cal_si_ppm(983.70, 988.70, 0.0, 224000.0), 5.0 / 224000.0 * 1.0e6, 1e-6);
    /* +40 ppm sample clock reads 988.70 * (1 - 40e-6) if the IF itself is nominal. */
    CHECK_NEAR(eczas_cal_si_ppm(988.70 / (1.0 + 40.0e-6), 988.70, 40.0, 224000.0), 0.0, 1e-6);
    CHECK_NEAR(eczas_cal_si_ppm(0.0, 988.70, 0.0, 224000.0), 0.0, 1e-12);
    CHECK_NEAR(eczas_cal_si_ppm(988.70, 988.70, 0.0, 0.0), 0.0, 1e-12);

    /* BFO -21 and a measured IF of 989 Hz. Nominal beat is 979 Hz, so the
     * SI reference is about -44.6 ppm. A fixed 988.70 Hz nominal would
     * report about -1.3 ppm and this check would fail. */
    CHECK_NEAR(eczas_cal_usb_if_nom_hz(225000.0, 224000.0, -21.0), 979.0, 1e-9);
    CHECK_NEAR(eczas_cal_usb_if_nom_hz(225000.0, 224000.0, -11.0), 989.0, 1e-9);
    CHECK_NEAR(eczas_cal_si_ppm(989.0,
                                eczas_cal_usb_if_nom_hz(225000.0, 224000.0, -21.0),
                                0.0, 224000.0),
               -10.0 / 224000.0 * 1.0e6, 1e-6);
    /* Same crystal, two BFO settings: the measured IF follows the BFO, so
     * the SI estimate stays put. */
    CHECK_NEAR(eczas_cal_si_ppm(999.0,
                                eczas_cal_usb_if_nom_hz(225000.0, 224000.0, -11.0),
                                0.0, 224000.0),
               eczas_cal_si_ppm(989.0,
                                eczas_cal_usb_if_nom_hz(225000.0, 224000.0, -21.0),
                                0.0, 224000.0),
               1e-9);
    CHECK_NEAR(eczas_cal_usb_if_nom_hz(225000.0, 0.0, -11.0), 0.0, 1e-12);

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
    {
        double sphere = eczas_cal_distance_m(52.24183, 21.00084,
                                             ECZAS_CAL_TX_LAT_DEG, ECZAS_CAL_TX_LON_DEG);
        double ell = eczas_cal_distance_wgs84_m(52.24183, 21.00084,
                                                ECZAS_CAL_TX_LAT_DEG, ECZAS_CAL_TX_LON_DEG);
        int64_t ns = eczas_cal_prop_delay_ns(52.24183, 21.00084, ECZAS_CAL_REFRACT, 0);
        int64_t ns_g = eczas_cal_prop_delay_ns(52.24183, 21.00084, ECZAS_CAL_REFRACT, 2500);
        /* Ellipsoid and sphere differ by hundreds of metres on this path. */
        CHECK(fabs(ell - sphere) > 100.0);
        CHECK(ns > 500000 && ns < 900000);
        CHECK(ns_g == ns + 2500);
        CHECK(eczas_cal_prop_delay_ns(52.24183, 21.00084, 0.5, 0) == 0);
    }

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

    {
        char loc[8];
        char edit[16];
        CHECK(eczas_cal_format_locator(52.0 + 0.5 / 24.0, 18.0 + 1.0 / 24.0, loc, sizeof loc) == 0);
        CHECK(strcmp(loc, "JO92AA") == 0);
        CHECK(eczas_cal_format_lat_edit(52.2418, edit, sizeof edit) == 0);
        CHECK(strcmp(edit, "+52.2418N") == 0);
        CHECK(eczas_cal_format_lon_edit(21.0456, edit, sizeof edit) == 0);
        CHECK(strcmp(edit, "+021.0456E") == 0);
        CHECK(eczas_cal_format_lon_edit(-21.0456, edit, sizeof edit) == 0);
        CHECK(strcmp(edit, "+021.0456W") == 0);
        CHECK(eczas_cal_format_delay_edit(1250, edit, sizeof edit) == 0);
        CHECK(strcmp(edit, "001250") == 0);
    }

    {
        eczas_hal_host_t host;
        eczas_hal_t hal;
        eczas_app_config_t cfg;
        eczas_app_t app;

        eczas_hal_host_init(&host, 8000.0);
        eczas_hal_host_bind(&host, &hal);
        eczas_app_config_init(&cfg);
        CHECK(eczas_app_init(&app, &cfg, &hal) == 0);
        CHECK(strcmp(app.lat, ECZAS_APP_LAT) == 0);
        CHECK(eczas_app_set_site(&app, 52.2418, 21.0456, 100, 700) == 0);
        CHECK(app.lat_hem == 'N' && app.lon_hem == 'E');
        CHECK(app.cfg.analog_delay_us == 100);
        CHECK(app.cfg.prop_delay_us == 700);
        CHECK(app.d_total_us == 100 + 700 - app.cfg.t0_offset_us);
        CHECK(eczas_app_set_prop_ns(&app, 700400) == 0);
        CHECK(app.cfg.prop_delay_ns == 700400);
        CHECK(app.d_total_ns == (100 - app.cfg.t0_offset_us) * 1000LL + 700400);
        CHECK(eczas_app_set_prop_ns(&app, -1) != 0);
        CHECK(eczas_app_set_site(&app, 91.0, 21.0, 0, 0) != 0);
        CHECK(eczas_app_set_site(&app, 52.0, 21.0, -1, 0) != 0);
        CHECK(eczas_app_set_site(NULL, 52.0, 21.0, 0, 0) != 0);
        eczas_hal_host_free(&host);
    }

    /* A site change must move the stored points by the delay difference.
     * Otherwise the last two hours keep the old propagation delay. */
    {
        eczas_hal_host_t host;
        eczas_hal_t hal;
        eczas_app_config_t cfg;
        eczas_app_t app;
        const int64_t start = 1796034600LL;
        int64_t before;
        int64_t old_d;
        int k;

        eczas_hal_host_init(&host, 8000.0);
        eczas_hal_host_bind(&host, &hal);
        eczas_app_config_init(&cfg);
        CHECK(eczas_app_init(&app, &cfg, &hal) == 0);
        eczas_hal_host_attach(&host, &app);
        for (k = 0; k < 8; k++) {
            eczas_demod_frame_t fr;
            eczas_time_fields_t f;
            double sample = (double)k * 3.0 * 8000.0;
            int64_t unix_sec = start + (int64_t)k * 3;

            memset(&f, 0, sizeof f);
            f.n3 = (uint32_t)((unix_sec - ECZAS_UNIX_EPOCH) / 3);
            f.tz = 1;
            memset(&fr, 0, sizeof fr);
            eczas_frame_encode(&f, fr.bytes);
            fr.t0_q16 = (int64_t)llround(sample * 65536.0);
            fr.D_deg = 36.0f;
            fr.cnr_db = 30.0f;
            fr.detector = ECZAS_DET_COHERENT;
            eczas_hal_host_advance(&host, (int64_t)llround(sample));
            eczas_app_on_frame(&app, &fr);
        }
        CHECK(eczas_app_fix(&app) == 1);
        CHECK(app.tk.n >= 2);
        before = app.tk.pt[0].local_ns;
        old_d = app.d_total_ns;
        CHECK(eczas_app_set_site(&app, 52.2418, 21.0456, 0, 700) == 0);
        CHECK(app.d_total_ns == old_d + 700000LL);
        CHECK(app.tk.pt[0].local_ns == before - 700000LL);
        CHECK(eczas_app_set_prop_ns(&app, 700400) == 0);
        CHECK(app.tk.pt[0].local_ns == before - 700400LL);
        eczas_hal_host_free(&host);
    }

    return check_summary("app_cal");
}
