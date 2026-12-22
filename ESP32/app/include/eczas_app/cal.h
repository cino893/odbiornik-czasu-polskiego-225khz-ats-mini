#ifndef ECZAS_APP_CAL_H
#define ECZAS_APP_CAL_H

#include <stddef.h>
#include <stdint.h>

/* Time-calibration helpers: Maidenhead locator / decimal lat-lon,
 * propagation delay to the Solec Kujawski 225 kHz transmitter, and a
 * digit-by-digit editor (rotate a cell, click to confirm, comma or dot).
 *
 * Independent implementation from public Maidenhead and WGS-84 formulas.
 * No third-party receiver source is used.
 */

#define ECZAS_CAL_TX_LAT_DEG  53.018611
#define ECZAS_CAL_TX_LON_DEG  18.261389
#define ECZAS_CAL_C_M_PER_S   299792458.0
#define ECZAS_CAL_EARTH_M     6371000.0
#define ECZAS_CAL_WGS84_A_M   6378137.0
#define ECZAS_CAL_WGS84_F     (1.0 / 298.257223563)
/* Default radio refractive index. Uncertainty is about 0.0001, not a measurement. */
#define ECZAS_CAL_REFRACT     1.000315
#define ECZAS_CAL_DELAY_MAX_US 200000

typedef enum eczas_cal_edit_kind {
    ECZAS_CAL_EDIT_LOCATOR = 0,
    ECZAS_CAL_EDIT_LAT = 1,
    ECZAS_CAL_EDIT_LON = 2,
    ECZAS_CAL_EDIT_DELAY = 3
} eczas_cal_edit_kind_t;

typedef struct eczas_cal_edit {
    eczas_cal_edit_kind_t kind;
    char text[16];
    uint8_t len;
    uint8_t cursor;
} eczas_cal_edit_t;

/* Parse a 4- or 6-character Maidenhead locator. Centre of the square.
 * Returns 0 on success, -1 if the text is not a locator.
 */
int eczas_cal_parse_locator(const char *text, double *lat_deg, double *lon_deg);

/* Parse decimal degrees. Accepts '.' or ',' as the decimal separator.
 * lat in [-90, 90], lon in [-180, 180]. Returns 0 on success.
 */
int eczas_cal_parse_deg(const char *text, int is_lat, double *deg_out);

/* Great-circle distance in metres (haversine, mean Earth radius).
 * Kept for callers that still want the spherical value.
 */
double eczas_cal_distance_m(double lat1_deg, double lon1_deg,
                            double lat2_deg, double lon2_deg);

/* WGS-84 geodesic distance in metres. 0 if a coordinate is invalid. */
double eczas_cal_distance_wgs84_m(double lat1_deg, double lon1_deg,
                                  double lat2_deg, double lon2_deg);

/* Propagation delay in nanoseconds: WGS-84 path, refractive index, plus a
 * separate ground-wave delay. ground_ns is not folded into the distance.
 * Returns 0 if the position is invalid.
 */
int64_t eczas_cal_prop_delay_ns(double lat_deg, double lon_deg,
                                double refract, int64_t ground_ns);

/* Same delay, rounded to the nearest microsecond. Uses the default
 * refractive index and zero ground delay.
 */
int64_t eczas_cal_prop_delay_us(double lat_deg, double lon_deg);

/* Expected USB beat for the PCSK-225 carrier after the SI4732 LO and BFO.
 * tune_hz is the SI4732 tune frequency (ATS-Mini PCSK-225 USB: 224000).
 * bfo_hz is the BFO offset applied to the chip. The handoff formula is
 * carrier - tune + bfo, which is 1000 + bfo when the LO sits 1 kHz below
 * the 225 kHz carrier. The BFO sign has not been checked on a live radio.
 * Returns 0 if the tune or the result is not usable.
 */
double eczas_cal_usb_if_nom_hz(double carrier_hz, double tune_hz, double bfo_hz);

/* SI4732 LO error in ppm from the measured IF.
 * f_if_meas_hz is in ESP32 sample-clock hertz. esp_ppm is the local
 * sample-clock error (positive = fast), which scales that reading.
 * lo_hz is the SI4732 tune frequency (ATS-Mini PCSK-225: 224000).
 * Positive result = SI reference fast = LO high = USB IF low.
 * Returns 0 if the IF or LO is not usable.
 */
double eczas_cal_si_ppm(double f_if_meas_hz, double f_if_nom_hz,
                        double esp_ppm, double lo_hz);

/* Format NMEA DDMM.MMMM / DDDMM.MMMM (no hemisphere). */
int eczas_cal_nmea_lat(double lat_deg, char *dst, size_t cap, char *hem);
int eczas_cal_nmea_lon(double lon_deg, char *dst, size_t cap, char *hem);

/* 6-character Maidenhead locator of a WGS-84 position. dst needs 7 bytes. */
int eczas_cal_format_locator(double lat_deg, double lon_deg, char *dst, size_t cap);

/* Digit-editor templates: "+52.2418N" (9) and "+021.0456E" (10). */
int eczas_cal_format_lat_edit(double lat_deg, char *dst, size_t cap);
int eczas_cal_format_lon_edit(double lon_deg, char *dst, size_t cap);
int eczas_cal_format_delay_edit(int64_t delay_us, char *dst, size_t cap);

void eczas_cal_edit_begin(eczas_cal_edit_t *ed, eczas_cal_edit_kind_t kind,
                          const char *initial);
void eczas_cal_edit_rotate(eczas_cal_edit_t *ed, int dir);
/* Confirm the current cell and move to the next. Returns 1 when the last
 * cell was confirmed (caller should commit), 0 otherwise, -1 on error.
 */
int eczas_cal_edit_confirm(eczas_cal_edit_t *ed);
int eczas_cal_edit_commit_locator(const eczas_cal_edit_t *ed,
                                  double *lat_deg, double *lon_deg);
int eczas_cal_edit_commit_deg(const eczas_cal_edit_t *ed, int is_lat,
                              double *deg_out);
int eczas_cal_edit_commit_delay(const eczas_cal_edit_t *ed, int64_t *delay_us);

#endif
