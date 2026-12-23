#include "eczas_app/app.h"

#include "eczas_app/cal.h"
#include "eczas_app/diag.h"
#include "eczas_app/nmea.h"

#include "eczas/config.h"
#include "eczas/frame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define APP_SANITY_US 50000LL
#define APP_HOLDOVER_US (24LL * 3600LL * 1000000LL)
#define APP_PPS_WIDTH_US 100000LL
#define APP_LED1_US 500000LL
/* A refit this close to a 1PPS edge must not move that edge across `now`. */
#define APP_PULSE_GUARD_US 1000LL

static int64_t i64_abs(int64_t v)
{
    return v < 0 ? -v : v;
}

static int64_t cfg_i64(const eczas_hal_t *hal, const char *key, int64_t fallback)
{
    char buf[64];
    char *end = NULL;
    long long v;

    if (!hal->cfg_get)
        return fallback;
    buf[0] = 0;
    if (hal->cfg_get(hal->ctx, key, buf, sizeof buf) != 0)
        return fallback;
    v = strtoll(buf, &end, 10);
    if (end == buf)
        return fallback;
    return (int64_t)v;
}

static void copy_pos(char *dst, size_t n, const char *src, const char *fallback)
{
    const char *s = (src && src[0]) ? src : fallback;

    /* The config array may be full with no terminator. */
    snprintf(dst, n, "%.*s", (int)(n - 1), s);
}

void eczas_app_config_init(eczas_app_config_t *cfg)
{
    memset(cfg, 0, sizeof *cfg);
    cfg->t0_offset_us = ECZAS_T0_OFFSET_US;
    cfg->lat_hem = 'N';
    cfg->lon_hem = 'E';
    snprintf(cfg->lat, sizeof cfg->lat, "%s", ECZAS_APP_LAT);
    snprintf(cfg->lon, sizeof cfg->lon, "%s", ECZAS_APP_LON);
}

static int64_t prop_ns_of(const eczas_app_t *app)
{
    if (app->cfg.prop_delay_ns > 0)
        return app->cfg.prop_delay_ns;
    return app->cfg.prop_delay_us * 1000LL;
}

static void recompute_d(eczas_app_t *app)
{
    int64_t ns = (app->cfg.digital_delay_us
        + app->cfg.analog_delay_us
        - app->cfg.t0_offset_us) * 1000LL
        + prop_ns_of(app);

    app->d_total_ns = ns;
    if (ns >= 0)
        app->d_total_us = (ns + 500LL) / 1000LL;
    else
        app->d_total_us = -((-ns + 500LL) / 1000LL);
}

int eczas_app_init(eczas_app_t *app, const eczas_app_config_t *cfg, const eczas_hal_t *hal)
{
    if (!app || !hal || !hal->now_us || !hal->sample_to_local_us)
        return -1;
    memset(app, 0, sizeof *app);
    app->hal = *hal;
    if (cfg)
        app->cfg = *cfg;
    else
        eczas_app_config_init(&app->cfg);

    app->cfg.digital_delay_us = cfg_i64(hal, "digital_delay_us", app->cfg.digital_delay_us);
    app->cfg.analog_delay_us = cfg_i64(hal, "analog_delay_us", app->cfg.analog_delay_us);
    app->cfg.prop_delay_us = cfg_i64(hal, "prop_delay_us", app->cfg.prop_delay_us);
    app->cfg.prop_delay_ns = cfg_i64(hal, "prop_delay_ns", app->cfg.prop_delay_ns);
    app->cfg.t0_offset_us = cfg_i64(hal, "t0_offset_us", app->cfg.t0_offset_us);
    recompute_d(app);

    copy_pos(app->lat, sizeof app->lat, app->cfg.lat, ECZAS_APP_LAT);
    copy_pos(app->lon, sizeof app->lon, app->cfg.lon, ECZAS_APP_LON);
    app->lat_hem = app->cfg.lat_hem ? app->cfg.lat_hem : 'N';
    app->lon_hem = app->cfg.lon_hem ? app->cfg.lon_hem : 'E';

    eczas_tk_init(&app->tk);
    app->polled_us = -1;
    app->emit_unix = -1;
    app->pulse_unix = -1;
    app->pulse_local = 0;
    app->pulse_valid = 1;
    app->pulse_leap60 = 0;
    return 0;
}

int eczas_app_fix(const eczas_app_t *app)
{
    return app && app->fix;
}

int eczas_app_precise(const eczas_app_t *app)
{
    return app && app->fix && app->precise;
}

int64_t eczas_app_unc_ns(const eczas_app_t *app)
{
    return app ? app->unc_ns : 0;
}

int64_t eczas_app_emit_unix(const eczas_app_t *app)
{
    return app ? app->emit_unix : -1;
}

double eczas_app_ppm(const eczas_app_t *app)
{
    return app ? eczas_tk_ppm(&app->tk) : 0.0;
}

double eczas_app_ppm_unc(const eczas_app_t *app)
{
    return app ? eczas_tk_ppm_unc(&app->tk) : 0.0;
}

int64_t eczas_app_loop_phase_ns(const eczas_app_t *app)
{
    int64_t local_ns;

    if (!app || !eczas_tk_have(&app->tk) || app->polled_us < 0)
        return 0;
    local_ns = app->polled_us * 1000LL;
    return eczas_tk_applied_posix_ns(&app->tk, local_ns)
        - eczas_tk_model_posix_ns(&app->tk, local_ns);
}

int64_t eczas_app_local_ns(const eczas_app_t *app)
{
    if (!app || app->polled_us < 0)
        return -1;
    return app->polled_us * 1000LL;
}

int64_t eczas_app_sync_age_s(const eczas_app_t *app)
{
    int64_t posix;
    int64_t age;

    if (!app || !app->have_last || app->polled_us < 0)
        return -1;
    posix = eczas_app_posix_us(app, app->polled_us);
    if (posix <= 0)
        return -1;
    age = (posix - app->last_posix_us) / 1000000LL;
    return age < 0 ? 0 : age;
}

const char *eczas_app_time_source(const eczas_app_t *app)
{
    if (!app || !app->have_last)
        return "unset";
    if (app->fix)
        return "PCSK-225";
    return "holdover";
}

/* Points are stored on the corrected local axis, raw t0 minus D_total.
 * A delay change moves that axis, so the stored points, the model and the
 * output line move with it. Otherwise the last two hours keep the old delay.
 */
static void shift_points_for_delay(eczas_app_t *app, int64_t old_d_ns)
{
    eczas_tk_shift_local_ns(&app->tk, old_d_ns - app->d_total_ns);
}

int eczas_app_set_prop_ns(eczas_app_t *app, int64_t prop_delay_ns)
{
    int64_t old_d_ns;

    if (!app)
        return -1;
    if (prop_delay_ns < 0 || prop_delay_ns > ECZAS_CAL_DELAY_MAX_US * 1000LL)
        return -1;
    old_d_ns = app->d_total_ns;
    app->cfg.prop_delay_ns = prop_delay_ns;
    app->cfg.prop_delay_us = (prop_delay_ns + 500LL) / 1000LL;
    recompute_d(app);
    shift_points_for_delay(app, old_d_ns);
    return 0;
}

int eczas_app_set_site(eczas_app_t *app, double lat_deg, double lon_deg,
                       int64_t analog_delay_us, int64_t prop_delay_us)
{
    char lat[16];
    char lon[16];
    char lat_hem = 'N';
    char lon_hem = 'E';
    int64_t old_d_ns;

    if (!app)
        return -1;
    if (analog_delay_us < 0 || analog_delay_us > ECZAS_CAL_DELAY_MAX_US)
        return -1;
    if (prop_delay_us < 0 || prop_delay_us > ECZAS_CAL_DELAY_MAX_US)
        return -1;
    if (eczas_cal_nmea_lat(lat_deg, lat, sizeof lat, &lat_hem) != 0)
        return -1;
    if (eczas_cal_nmea_lon(lon_deg, lon, sizeof lon, &lon_hem) != 0)
        return -1;
    old_d_ns = app->d_total_ns;
    snprintf(app->lat, sizeof app->lat, "%s", lat);
    snprintf(app->lon, sizeof app->lon, "%s", lon);
    app->lat_hem = lat_hem;
    app->lon_hem = lon_hem;
    snprintf(app->cfg.lat, sizeof app->cfg.lat, "%s", lat);
    snprintf(app->cfg.lon, sizeof app->cfg.lon, "%s", lon);
    app->cfg.lat_hem = lat_hem;
    app->cfg.lon_hem = lon_hem;
    app->cfg.analog_delay_us = analog_delay_us;
    app->cfg.prop_delay_us = prop_delay_us;
    app->cfg.prop_delay_ns = prop_delay_us * 1000LL;
    recompute_d(app);
    shift_points_for_delay(app, old_d_ns);
    return 0;
}

static int64_t leap_M(const eczas_app_t *app)
{
    if (!app->leap_insert && !app->leap_delete)
        return 0;
    return eczas_tk_local_for_posix_us(&app->tk, app->leap_posix * 1000000LL);
}

/* The fit's local axis drops the leap second the same way POSIX does:
 * a frame at or after an announced leap is fitted at local - shift
 * (insert +1 s, delete -1 s). Adding the shift maps fit back to local.
 */
static int64_t leap_shift_us(const eczas_app_t *app, int64_t unix_sec)
{
    if (app->leap_insert && unix_sec >= app->leap_posix)
        return 1000000LL;
    if (app->leap_delete && unix_sec >= app->leap_posix)
        return -1000000LL;
    return 0;
}

int64_t eczas_app_posix_us(const eczas_app_t *app, int64_t raw_local_us)
{
    int64_t M;

    if (!app || !eczas_tk_have(&app->tk))
        return 0;
    if (app->leap_insert) {
        M = leap_M(app);
        if (raw_local_us >= M + 1000000LL)
            return eczas_tk_applied_posix_us(&app->tk, raw_local_us - 1000000LL);
        if (raw_local_us >= M)
            return (app->leap_posix - 1) * 1000000LL;
    } else if (app->leap_delete) {
        M = leap_M(app);
        if (raw_local_us >= M - 1000000LL)
            return eczas_tk_applied_posix_us(&app->tk, raw_local_us + 1000000LL);
    }
    return eczas_tk_applied_posix_us(&app->tk, raw_local_us);
}

static void write_diag(eczas_app_t *app, const char *line)
{
    size_t n;

    if (!app->hal.uart_diag_write || !line)
        return;
    n = strlen(line);
    app->hal.uart_diag_write(app->hal.ctx, (const uint8_t *)line, n);
}

static void evt(eczas_app_t *app, const char *text)
{
    char buf[160];

    if (eczas_diag_evt(buf, sizeof buf, text) > 0)
        write_diag(app, buf);
}

static void led(eczas_app_t *app, int id, int on)
{
    if (app->hal.led_set)
        app->hal.led_set(app->hal.ctx, id, on ? 1 : 0);
}

static void set_fix(eczas_app_t *app, int on)
{
    if (app->fix == on)
        return;
    app->fix = on;
    if (!on)
        app->precise = 0;
    if (on)
        app->ever_fix = 1;
    evt(app, on ? "FIX on" : "FIX off");
    if (on && !app->led3_lit) {
        led(app, ECZAS_LED_FIX, 1);
        app->led3_lit = 1;
    } else if (!on && app->led3_lit) {
        led(app, ECZAS_LED_FIX, 0);
        app->led3_lit = 0;
    }
}

static int64_t next_quarter_midnight(int64_t unix_sec)
{
    static const int months[5] = {1, 4, 7, 10, 1};
    int year, month, day, hour, min, sec;
    int i;

    eczas_civil_from_unix(unix_sec, &year, &month, &day, &hour, &min, &sec);
    for (i = 0; i < 5; i++) {
        int y = year;
        int mo = months[i];
        int64_t mid;

        if (i == 4)
            y = year + 1;
        mid = eczas_unix_from_civil(y, mo, 1, 0, 0, 0);
        if (mid > unix_sec)
            return mid;
    }
    return eczas_unix_from_civil(year + 1, 1, 1, 0, 0, 0);
}

/* 23:59:59 of a negative leap never starts. */
static int skipped_unix(const eczas_app_t *app, int64_t unix_sec)
{
    return app->leap_delete && unix_sec == app->leap_posix - 1;
}

/* Local start of a POSIX second. Undefined for a skipped second. */
static int64_t local_of_unix(const eczas_app_t *app, int64_t unix_sec)
{
    return eczas_tk_local_for_posix_us(&app->tk, unix_sec * 1000000LL)
        + leap_shift_us(app, unix_sec);
}

static void plan_pulse(eczas_app_t *app, int64_t after)
{
    int64_t posix_now;
    int64_t sec0;
    int64_t best_local = INT64_MAX;
    int64_t best_unix = -1;
    int best_leap = 0;
    int found = 0;
    int k;

    if (!eczas_tk_have(&app->tk)) {
        int64_t n;

        if (after < 0)
            n = 0;
        else
            n = (after / 1000000LL + 1LL) * 1000000LL;
        app->pulse_local = n;
        app->pulse_unix = -1;
        app->pulse_leap60 = 0;
        app->pulse_valid = 1;
        return;
    }

    /* A frame handled within the guard of an edge refits the clock by up
     * to the snap size: keep the imminent pulse instead of dropping it,
     * and never plan a second one right after the edge just sent. */
    if (app->pulse_valid && app->pulse_unix >= 0 && app->pulse_local > after
        && app->pulse_local - after <= APP_PULSE_GUARD_US)
        return;

    posix_now = eczas_tk_applied_posix_us(&app->tk, after);
    sec0 = posix_now / 1000000LL - 2;
    for (k = 0; k < 8; k++) {
        int64_t s = sec0 + k;
        int64_t loc;

        if (skipped_unix(app, s))
            continue;
        loc = local_of_unix(app, s);
        if (app->have_sent_pulse && loc - app->sent_pulse_local < APP_PULSE_GUARD_US)
            continue;
        if (loc > after && loc < best_local) {
            best_local = loc;
            best_unix = s;
            best_leap = 0;
            found = 1;
        }
    }
    if (app->leap_insert && !app->leap_passed) {
        int64_t loc = leap_M(app);

        if (app->have_sent_pulse && loc - app->sent_pulse_local < APP_PULSE_GUARD_US)
            loc = INT64_MIN;
        if (loc > after && loc < best_local) {
            best_local = loc;
            best_unix = app->leap_posix - 1;
            best_leap = 1;
            found = 1;
        }
    }
    if (!found) {
        best_local = after + 1000000LL;
        best_unix = posix_now / 1000000LL + 1;
        best_leap = 0;
    }
    app->pulse_local = best_local;
    app->pulse_unix = best_unix;
    app->pulse_leap60 = best_leap;
    app->pulse_valid = 1;
}

static void refresh_fix_drop(eczas_app_t *app)
{
    int64_t sec;

    if (!app->have_last || !eczas_tk_have(&app->tk)) {
        app->have_fix_drop = 0;
        return;
    }
    /* 24 h of elapsed time after the last frame, measured along the fit
     * and moved to local by that frame's own leap shift. A POSIX + 86400
     * deadline would be 1 s long or short across a leap, and would have
     * no local instant at all on a deleted 23:59:59. */
    sec = app->last_posix_us / 1000000LL;
    app->fix_drop_local = eczas_tk_local_for_posix_us(&app->tk,
                                                      app->last_posix_us + APP_HOLDOVER_US)
        + leap_shift_us(app, sec);
    app->have_fix_drop = 1;
}

static void note_accept(eczas_app_t *app, int64_t posix_us)
{
    app->have_last = 1;
    app->last_posix_us = posix_us;
    app->reject.valid = 0;
    set_fix(app, 1);
    refresh_fix_drop(app);
}

static void arm_led1_at_next_edge(eczas_app_t *app, int64_t now)
{
    plan_pulse(app, now);
    if (!app->pulse_valid)
        return;
    app->led1_on_local = app->pulse_local;
    app->led1_pending = 1;
}

static int pair_ok(const eczas_app_t *app, const eczas_app_cand_t *a,
                   const eczas_app_cand_t *b)
{
    int64_t dT = b->posix_us - a->posix_us;
    int64_t dL = b->raw_local_us - a->raw_local_us;
    int64_t expect = dL;

    if (dT <= 0 || dL <= 0)
        return 0;
    if (app->leap_insert && a->unix_sec < app->leap_posix && b->unix_sec >= app->leap_posix)
        expect = dL - 1000000LL;
    if (app->leap_delete && a->unix_sec < app->leap_posix && b->unix_sec >= app->leap_posix)
        expect = dL + 1000000LL;
    return i64_abs(dT - expect) <= APP_SANITY_US;
}

static int64_t sample_local_ns(const eczas_app_t *app, int64_t sample_q16)
{
    if (app->hal.sample_to_local_ns)
        return app->hal.sample_to_local_ns(app->hal.ctx, sample_q16);
    return app->hal.sample_to_local_us(app->hal.ctx, sample_q16) * 1000LL;
}

static void push_fit(eczas_app_t *app, int64_t fit_local_ns, int64_t posix_us)
{
    eczas_tk_add_point_ns(&app->tk, fit_local_ns, posix_us * 1000LL);
}

static int64_t fit_local_of(const eczas_app_t *app, int64_t corrected, int64_t unix_sec)
{
    return corrected - leap_shift_us(app, unix_sec);
}

static int64_t fit_local_ns_of(const eczas_app_t *app, int64_t corrected_ns, int64_t unix_sec)
{
    return corrected_ns - leap_shift_us(app, unix_sec) * 1000LL;
}

/* A passed leap is retired once the transmitter has cleared LS and every
 * point the fit uses is from after it. Moving tk's local axis by the
 * leap shift turns "fit local + shift" into plain local for all post-leap
 * instants, so local_of_unix, eczas_app_posix_us, the sanity model and
 * any running slew read exactly what they read before, and a later
 * announcement can be adopted without a reboot.
 */
static void retire_leap(eczas_app_t *app, const eczas_time_fields_t *f)
{
    if (!app->leap_passed || f->ls)
        return;
    if (eczas_tk_window_oldest_posix_us(&app->tk) < app->leap_posix * 1000000LL)
        return;
    eczas_tk_shift_local(&app->tk, leap_shift_us(app, app->leap_posix));
    /* A pre-leap reject would need the leap offset to pair. */
    if (app->reject.valid && app->reject.unix_sec < app->leap_posix)
        app->reject.valid = 0;
    app->leap_insert = 0;
    app->leap_delete = 0;
    app->leap_passed = 0;
    app->leap_evt_sent = 0;
    app->leap_posix = 0;
}

static void adopt_leap(eczas_app_t *app, const eczas_time_fields_t *f, int64_t unix_sec)
{
    if (app->leap_insert || app->leap_delete) {
        if (unix_sec >= app->leap_posix)
            app->leap_passed = 1;
    }
    if (app->leap_passed)
        return;
    if (f->ls) {
        app->leap_posix = next_quarter_midnight(unix_sec);
        app->leap_insert = (f->lss == 0);
        app->leap_delete = (f->lss != 0);
        app->leap_evt_sent = 0;
    } else {
        app->leap_insert = 0;
        app->leap_delete = 0;
    }
}

static void lock_points(eczas_app_t *app, const eczas_app_cand_t *a,
                        const eczas_app_cand_t *b, int64_t now)
{
    int stepped;

    eczas_tk_clear_points(&app->tk);
    app->resid_n = 0;
    app->mad_run = 0;
    app->mad_sign = 0;
    push_fit(app, a->fit_local_ns, a->posix_us);
    push_fit(app, b->fit_local_ns, b->posix_us);
    stepped = eczas_tk_apply(&app->tk, now, 1, NULL);
    if (stepped > 0) {
        app->precise = 0;
        evt(app, "STEP");
    }
    note_accept(app, b->posix_us);
    arm_led1_at_next_edge(app, now);
}

static const char *codec_status(eczas_frame_status_t st)
{
    switch (st) {
    case ECZAS_FRAME_OK: return "OK";
    case ECZAS_FRAME_OK_RS: return "OK_RS";
    case ECZAS_FRAME_OK_SK1: return "OK_SK1";
    case ECZAS_FRAME_NOT_TIME: return "NOT_TIME";
    case ECZAS_FRAME_BAD_STATIC: return "BAD_STATIC";
    case ECZAS_FRAME_BAD_RS: return "BAD_RS";
    case ECZAS_FRAME_BAD_CRC: return "BAD_CRC";
    default: return "BAD";
    }
}

static int ok_star(eczas_frame_status_t st)
{
    return st == ECZAS_FRAME_OK || st == ECZAS_FRAME_OK_RS || st == ECZAS_FRAME_OK_SK1;
}

static void format_iso(char *buf, size_t n, int64_t posix_us)
{
    int year, month, day, hour, min, sec;
    int64_t sec_i = posix_us / 1000000LL;

    if (posix_us < 0 && (posix_us % 1000000LL) != 0)
        sec_i -= 1;
    eczas_civil_from_unix(sec_i, &year, &month, &day, &hour, &min, &sec);
    snprintf(buf, n, "%04d-%02d-%02dT%02d:%02d:%02dZ",
             year, month, day, hour, min, sec);
}

static void emit_frm(eczas_app_t *app, int64_t raw_local, const uint8_t bytes[12],
                     const char *status, int rs_nerr, double d_deg, int coherent,
                     int have_utc, int64_t posix_us)
{
    char line[192];
    char iso[40];
    const char *utc = NULL;

    if (have_utc) {
        format_iso(iso, sizeof iso, posix_us);
        utc = iso;
    }
    if (eczas_diag_frm(line, sizeof line, raw_local, bytes, status, rs_nerr,
                       d_deg, coherent, utc) > 0)
        write_diag(app, line);
}

void eczas_app_on_dcd(void *user, int on, int64_t sample_q16)
{
    eczas_app_t *app = user;

    if (!app)
        return;
    /* sample_to_local_us stamps the host log with this sample; LED2
     * follows the demodulator's DCD edges (0x60 through t0+1.92 s). */
    (void)app->hal.sample_to_local_us(app->hal.ctx, sample_q16);
    led(app, ECZAS_LED_DCD, on);
}

void eczas_app_on_frame(void *user, const eczas_demod_frame_t *frame)
{
    eczas_app_t *app = user;
    uint8_t out[12];
    eczas_time_fields_t fields;
    int rs_nerr = 0;
    eczas_frame_status_t st;
    int64_t raw;
    int64_t corrected;
    int64_t raw_ns;
    int64_t corrected_ns;
    int64_t now;
    int coherent;
    int foreign;
    const char *status;
    int64_t posix_us = 0;
    int64_t unix_sec = 0;

    if (!app || !frame)
        return;

    raw = app->hal.sample_to_local_us(app->hal.ctx, frame->t0_q16);
    corrected = raw - app->d_total_us;
    raw_ns = sample_local_ns(app, frame->t0_q16);
    corrected_ns = raw_ns - app->d_total_ns;
    now = app->hal.now_us(app->hal.ctx);
    coherent = (frame->detector != ECZAS_DET_DIFFERENTIAL);
    foreign = frame->foreign || frame->bytes[2] == 0x1F;

    memset(&fields, 0, sizeof fields);
    st = eczas_frame_decode(frame->bytes, out, &fields, &rs_nerr);

    if (foreign) {
        emit_frm(app, raw, frame->bytes, "OTHER1F", 0, frame->D_deg, coherent, 0, 0);
        return;
    }
    if (!ok_star(st)) {
        emit_frm(app, raw, frame->bytes, codec_status(st), rs_nerr,
                 frame->D_deg, coherent, 0, 0);
        return;
    }

    posix_us = eczas_fields_to_unix(&fields) * 1000000LL;
    unix_sec = eczas_fields_to_unix(&fields);
    status = codec_status(st);

    if (!eczas_tk_have(&app->tk)) {
        eczas_app_cand_t cur;

        memset(&cur, 0, sizeof cur);
        cur.valid = 1;
        cur.posix_us = posix_us;
        cur.raw_local_us = raw;
        cur.fit_local_us = corrected;
        cur.raw_local_ns = raw_ns;
        cur.fit_local_ns = corrected_ns;
        cur.unix_sec = unix_sec;
        emit_frm(app, raw, frame->bytes, status, rs_nerr, frame->D_deg, coherent, 1, posix_us);
        if (!app->pending.valid) {
            app->pending = cur;
            return;
        }
        if (!pair_ok(app, &app->pending, &cur)) {
            app->pending = cur;
            return;
        }
        /* Both frames are accepted together. Leap flags on the pair
         * are taken from this frame before the fit, then from both. */
        adopt_leap(app, &fields, unix_sec);
        app->pending.fit_local_us = fit_local_of(app, app->pending.raw_local_us - app->d_total_us,
                                                 app->pending.unix_sec);
        app->pending.fit_local_ns = fit_local_ns_of(app,
            app->pending.raw_local_ns - app->d_total_ns,
            app->pending.unix_sec);
        cur.fit_local_us = fit_local_of(app, corrected, unix_sec);
        cur.fit_local_ns = fit_local_ns_of(app, corrected_ns, unix_sec);
        lock_points(app, &app->pending, &cur, now);
        adopt_leap(app, &fields, unix_sec);
        retire_leap(app, &fields);
        app->pending.valid = 0;
        plan_pulse(app, now);
        return;
    }

    {
        int64_t fit = fit_local_of(app, corrected, unix_sec);
        int64_t fit_ns = fit_local_ns_of(app, corrected_ns, unix_sec);
        int64_t pred = eczas_tk_model_posix_us(&app->tk, fit);
        int64_t err = posix_us - pred;
        int accept = i64_abs(err) <= APP_SANITY_US;
        eczas_app_cand_t cur;

        if (!accept && (app->leap_insert || app->leap_delete)
            && i64_abs(i64_abs(err) - 1000000LL) <= APP_SANITY_US)
            accept = 1;

        memset(&cur, 0, sizeof cur);
        cur.valid = 1;
        cur.posix_us = posix_us;
        cur.raw_local_us = raw;
        cur.fit_local_us = fit;
        cur.raw_local_ns = raw_ns;
        cur.fit_local_ns = fit_ns;
        cur.unix_sec = unix_sec;

        {
            int mad_reject = 0;
            int64_t err_ns = 0;

            if (accept && app->resid_n >= 8 && !app->leap_insert && !app->leap_delete) {
                int64_t sorted[64];
                int64_t dev[64];
                int n = app->resid_n;
                int a, b;
                int64_t med, mad, gate;
                int64_t pred_ns = eczas_tk_model_posix_ns(&app->tk, fit_ns);

                err_ns = posix_us * 1000LL - pred_ns;
                for (a = 0; a < n; a++)
                    sorted[a] = app->resid_ns[a];
                for (a = 1; a < n; a++) {
                    int64_t v = sorted[a];
                    b = a;
                    while (b > 0 && sorted[b - 1] > v) {
                        sorted[b] = sorted[b - 1];
                        b--;
                    }
                    sorted[b] = v;
                }
                med = sorted[n / 2];
                for (a = 0; a < n; a++) {
                    int64_t d = app->resid_ns[a] - med;
                    dev[a] = d < 0 ? -d : d;
                }
                for (a = 1; a < n; a++) {
                    int64_t v = dev[a];
                    b = a;
                    while (b > 0 && dev[b - 1] > v) {
                        dev[b] = dev[b - 1];
                        b--;
                    }
                    dev[b] = v;
                }
                mad = dev[n / 2];
                /* 200 ns is below the frame noise. Keep a floor of 5 us
                 * so a quiet averaged window does not reject ordinary frames. */
                if (mad < 5000)
                    mad = 5000;
                gate = 5 * mad;
                if (err_ns - med > gate || med - err_ns > gate) {
                    accept = 0;
                    mad_reject = 1;
                }
            }

            if (!accept && mad_reject) {
                int sign = (err_ns >= 0) ? 1 : -1;

                emit_frm(app, raw, frame->bytes, "MAD_SKIP", rs_nerr, frame->D_deg,
                         coherent, 1, posix_us);
                if (sign == app->mad_sign)
                    app->mad_run++;
                else {
                    app->mad_sign = sign;
                    app->mad_run = 1;
                }
                /* A shift that stays is not an outlier. Take the new points
                 * and let the continuous loop follow. Do not step. */
                if (app->mad_run < 10)
                    return;
                accept = 1;
                app->mad_run = 0;
                app->mad_sign = 0;
            }
        }

        if (accept) {
            int stepped;
            int64_t pred_ns = eczas_tk_model_posix_ns(&app->tk, fit_ns);
            int64_t err_ns = posix_us * 1000LL - pred_ns;
            emit_frm(app, raw, frame->bytes, status, rs_nerr, frame->D_deg,
                     coherent, 1, posix_us);
            app->mad_run = 0;
            app->mad_sign = 0;
            if (app->resid_n < 64)
                app->resid_ns[app->resid_n++] = err_ns;
            else {
                memmove(&app->resid_ns[0], &app->resid_ns[1], 63 * sizeof app->resid_ns[0]);
                app->resid_ns[63] = err_ns;
            }
            push_fit(app, fit_ns, posix_us);
            stepped = eczas_tk_apply(&app->tk, now, 0, NULL);
            if (stepped > 0) {
                app->precise = 0;
                evt(app, "STEP");
            } else {
                app->precise = 1;
            }
            adopt_leap(app, &fields, unix_sec);
            retire_leap(app, &fields);
            note_accept(app, posix_us);
            arm_led1_at_next_edge(app, now);
            return;
        }

        emit_frm(app, raw, frame->bytes, "SANITY_REJECT", rs_nerr, frame->D_deg,
                 coherent, 1, posix_us);
        if (app->reject.valid && pair_ok(app, &app->reject, &cur)) {
            adopt_leap(app, &fields, unix_sec);
            app->reject.fit_local_us = fit_local_of(app,
                app->reject.raw_local_us - app->d_total_us, app->reject.unix_sec);
            app->reject.fit_local_ns = fit_local_ns_of(app,
                app->reject.raw_local_ns - app->d_total_ns,
                app->reject.unix_sec);
            cur.fit_local_us = fit_local_of(app, corrected, unix_sec);
            cur.fit_local_ns = fit_local_ns_of(app, corrected_ns, unix_sec);
            lock_points(app, &app->reject, &cur, now);
            adopt_leap(app, &fields, unix_sec);
            retire_leap(app, &fields);
            app->reject.valid = 0;
            plan_pulse(app, now);
            return;
        }
        app->reject = cur;
    }
}

void eczas_app_on_stats(void *user, const eczas_demod_stats_t *stats)
{
    eczas_app_t *app = user;
    char line[192];
    char iso[40];
    const char *utc = NULL;
    int have_age = 0;
    int64_t age = 0;
    int64_t local;
    int64_t posix_us;

    if (!app || !stats)
        return;
    app->adc_min = stats->adc_min;
    app->adc_max = stats->adc_max;
    app->adc_rms = stats->adc_rms;
    app->f_if_hz = stats->f_if_hz;
    app->cnr_db = stats->cnr_db;
    app->phase_rms = stats->phase_rms_deg;

    local = app->hal.sample_to_local_us(app->hal.ctx, stats->sample_q16);
    if (eczas_tk_have(&app->tk)) {
        posix_us = eczas_app_posix_us(app, local);
        format_iso(iso, sizeof iso, posix_us);
        utc = iso;
        if (app->have_last) {
            age = (posix_us - app->last_posix_us) / 1000000LL;
            if (age < 0)
                age = 0;
            have_age = 1;
        }
    }
    if (eczas_diag_sts(line, sizeof line, utc, app->fix, have_age, age,
                       app->adc_min, app->adc_max, app->adc_rms,
                       app->f_if_hz, app->cnr_db, app->phase_rms) > 0)
        write_diag(app, line);
}

static void emit_pulse(eczas_app_t *app)
{
    char sentence[128];
    char wire[140];
    int kind;
    int n;
    int leap = app->pulse_leap60;

    if (!app->ever_fix)
        kind = ECZAS_NMEA_NONE;
    else if (app->fix)
        kind = ECZAS_NMEA_ACTIVE;
    else
        kind = ECZAS_NMEA_HOLDOVER;

    n = eczas_nmea_rmc_at(sentence, sizeof sentence, kind,
                          leap ? app->pulse_unix : (app->pulse_unix < 0 ? 0 : app->pulse_unix),
                          leap, app->lat, app->lat_hem, app->lon, app->lon_hem);
    if (n < 0)
        return;
    if ((size_t)n + 2 >= sizeof wire)
        return;
    memcpy(wire, sentence, (size_t)n);
    wire[n++] = '\r';
    wire[n++] = '\n';

    app->emit_unix = app->pulse_unix;
    if (leap && !app->leap_evt_sent) {
        evt(app, "LEAP insert");
        app->leap_evt_sent = 1;
    }
    if (leap)
        app->leap_passed = 1;
    /* A deletion has no 23:59:60 pulse: it is the first pulse at or after
     * midnight, one second after 23:59:58. The 00:00:00 frame may already
     * have marked it passed if it was handled before this edge. */
    if (app->leap_delete && app->pulse_unix >= app->leap_posix) {
        if (!app->leap_evt_sent) {
            evt(app, "LEAP delete");
            app->leap_evt_sent = 1;
        }
        app->leap_passed = 1;
    }
    app->sent_pulse_local = app->pulse_local;
    app->have_sent_pulse = 1;

    if (app->hal.pps_schedule)
        app->hal.pps_schedule(app->hal.ctx, app->pulse_local, APP_PPS_WIDTH_US);
    if (app->hal.uart_nmea_write)
        app->hal.uart_nmea_write(app->hal.ctx, (const uint8_t *)wire, (size_t)n);

    if (!app->led4_lit) {
        led(app, ECZAS_LED_PPS, 1);
        app->led4_lit = 1;
    }
    app->led4_off_local = app->pulse_local + APP_PPS_WIDTH_US;
    app->pulse_valid = 0;
}

void eczas_app_poll(eczas_app_t *app)
{
    int64_t now;

    if (!app || !app->hal.now_us)
        return;
    now = app->hal.now_us(app->hal.ctx);
    app->polled_us = now;
    eczas_tk_service(&app->tk, now);

    if (app->fix && app->have_fix_drop && now >= app->fix_drop_local)
        set_fix(app, 0);

    {
        int64_t unc = 20000; /* 20 us floor: frame scatter, not a hardware measurement */
        int64_t age_s = 0;
        int hour = 12;

        if (app->have_last && eczas_tk_have(&app->tk)) {
            int64_t posix = eczas_app_posix_us(app, now);
            age_s = (posix - app->last_posix_us) / 1000000LL;
            if (age_s < 0)
                age_s = 0;
            hour = (int)((posix / 1000000LL / 3600LL) % 24LL);
            if (hour < 0)
                hour += 24;
        }
        if (!app->fix)
            unc += age_s * 1000; /* holdover: 1 us per second without a fresh frame */
        else if (age_s > 3)
            unc += (age_s - 3) * 200;
        if (hour >= 20 || hour < 4)
            unc *= 2; /* night scatter is larger; not measured on this radio */
        app->unc_ns = unc;
    }

    if (app->led1_pending && now >= app->led1_on_local) {
        if (!app->led1_lit) {
            led(app, ECZAS_LED_FRM, 1);
            app->led1_lit = 1;
        }
        app->led1_pending = 0;
        app->led1_off_local = app->led1_on_local + APP_LED1_US;
    }
    if (app->led1_lit && now >= app->led1_off_local) {
        led(app, ECZAS_LED_FRM, 0);
        app->led1_lit = 0;
    }
    if (app->led4_lit && now >= app->led4_off_local) {
        led(app, ECZAS_LED_PPS, 0);
        app->led4_lit = 0;
    }
    if (app->pulse_valid && now >= app->pulse_local)
        emit_pulse(app);

    plan_pulse(app, now);
}

int64_t eczas_app_next_event_us(const eczas_app_t *app)
{
    int64_t now;
    int64_t best;

    if (!app)
        return INT64_MAX;
    now = app->polled_us;
    best = INT64_MAX;
    if (app->pulse_valid && app->pulse_local > now && app->pulse_local < best)
        best = app->pulse_local;
    if (app->led1_pending && app->led1_on_local > now && app->led1_on_local < best)
        best = app->led1_on_local;
    if (app->led1_lit && app->led1_off_local > now && app->led1_off_local < best)
        best = app->led1_off_local;
    if (app->led4_lit && app->led4_off_local > now && app->led4_off_local < best)
        best = app->led4_off_local;
    if (app->fix && app->have_fix_drop && app->fix_drop_local > now
        && app->fix_drop_local < best)
        best = app->fix_drop_local;
    return best;
}
