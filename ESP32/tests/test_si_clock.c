#include "check.h"
#include "synth.h"
#include "eczas/demod.h"
#include "eczas_app/cal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Host split of the two clocks on the ATS-Mini path:
 * clock_ppm is the ESP32 sample clock, freq_offset_hz is the SI4732 IF.
 * The timekeeper PPM follows the sample clock. The SI estimate follows
 * the IF after the sample-clock scale is removed. */

typedef struct {
    double sum_f;
    int n_f;
} grab_t;

static void on_stats(void *user, const eczas_demod_stats_t *st)
{
    grab_t *g = user;
    if (st->locked && st->f_if_hz > 100.0f) {
        g->sum_f += (double)st->f_if_hz;
        g->n_f++;
    }
}

static double mean_if(double clock_ppm, double freq_off)
{
    eczas_synth_config_t sc;
    eczas_truth_t tr;
    grab_t g;
    int16_t *pcm = NULL;
    size_t n = 0;
    eczas_demod_t *d;
    eczas_demod_config_t cfg;
    double f = 0.0;

    eczas_synth_config_init(&sc);
    sc.fs = 8000.0;
    sc.f_if = 988.7;
    sc.duration_s = 45.0;
    sc.awgn = 1;
    sc.cnr_db = 30.0;
    sc.clock_ppm = clock_ppm;
    sc.freq_offset_hz = freq_off;
    sc.seed = 7;
    sc.rx = ECZAS_RX_SSB;
    sc.slots = ECZAS_SLOT_ALL_TIME;

    memset(&tr, 0, sizeof tr);
    eczas_truth_init(&tr);
    CHECK(eczas_synth_render(&sc, &pcm, &n, &tr) == 0);
    d = calloc(1, sizeof *d);
    CHECK(d != NULL);
    memset(&g, 0, sizeof g);
    eczas_demod_config_init(&cfg);
    cfg.fs_in = 8000;
    cfg.f_if_hz = 988.7f;
    cfg.acq_hz = 60.0f;
    cfg.mode = ECZAS_DEMOD_BOTH;
    CHECK(eczas_demod_init(d, &cfg, NULL, NULL, on_stats, &g) == 0);
    eczas_demod_process(d, pcm, n);
    CHECK(g.n_f >= 30);
    f = g.sum_f / (double)g.n_f;
    free(d);
    free(pcm);
    eczas_truth_free(&tr);
    return f;
}

int main(void)
{
    double f_esp;
    double f_si;
    double f_both;
    double si_esp;
    double si_only;
    double si_both;

    f_esp = mean_if(40.0, 0.0);
    si_esp = eczas_cal_si_ppm(f_esp, 988.7, 40.0, 224000.0);
    printf("esp +40 ppm: f_if %.3f Hz, SI estimate %+.2f ppm\n", f_esp, si_esp);
    CHECK(fabs(si_esp) < 1.5);

    f_si = mean_if(0.0, 5.0);
    si_only = eczas_cal_si_ppm(f_si, 988.7, 0.0, 224000.0);
    printf("SI IF +5 Hz: f_if %.3f Hz, SI estimate %+.2f ppm\n", f_si, si_only);
    CHECK_NEAR(si_only, -5.0 / 224000.0 * 1.0e6, 1.5);

    f_both = mean_if(40.0, 5.0);
    si_both = eczas_cal_si_ppm(f_both, 988.7, 40.0, 224000.0);
    printf("both: f_if %.3f Hz, SI estimate %+.2f ppm\n", f_both, si_both);
    CHECK_NEAR(si_both, -5.0 / 224000.0 * 1.0e6, 1.5);

    /* 40 ppm of sample clock moves this IF by about 0.04 Hz, under 0.3 ppm of the LO.
     * A 5 Hz IF shift is about 22 ppm, so the IF is the SI4732 clock meter. */
    CHECK(fabs(eczas_cal_si_ppm(f_esp, 988.7, 0.0, 224000.0)) < 0.5);
    CHECK(fabs(si_only) > 15.0);

    return check_summary("si_clock");
}
