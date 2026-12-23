#include "test_demod_util.h"

#include <stdint.h>

/* Public WAV mode counts. Absent files skip. demod.c is not changed.
 * The combined mode must still meet the existing real-WAV OK* bars.
 * These files are not IO11 recordings from this radio. */

#ifndef ECZAS_SAMPLES_DIR
#define ECZAS_SAMPLES_DIR ".samples"
#endif

static int count_ok(const char *name, int mode, int *ok_out, int *flip_out, int *slip_out)
{
    char path[512];
    int16_t *x = NULL;
    size_t n = 0;
    int32_t fs = 0;
    eczas_demod_t *d;
    eczas_demod_config_t cfg;
    demod_grab_t g;
    int i;
    int ok = 0;
    int flips = 0;
    int slips = 0;

    snprintf(path, sizeof path, "%s/%s", ECZAS_SAMPLES_DIR, name);
    if (eczas_wav_read(path, &fs, &x, &n) != 0) {
        printf("demod_mode_ablation: %s not available\n", path);
        return 77;
    }
    CHECK(demod_grab_init(&g, 256) == 0);
    d = calloc(1, sizeof *d);
    CHECK(d != NULL);
    eczas_demod_config_init(&cfg);
    cfg.fs_in = fs;
    cfg.f_if_hz = 1000.0f;
    cfg.acq_hz = 60.0f;
    cfg.mode = mode;
    CHECK(eczas_demod_init(d, &cfg, NULL, demod_on_frame, demod_on_stats, &g) == 0);
    eczas_demod_process(d, x, n);
    free(d);
    free(x);

    for (i = 0; i < g.n; i++) {
        int64_t unix_sec = 0;
        if (g.fr[i].foreign)
            continue;
        if (demod_ok_star(g.fr[i].bytes, &unix_sec)) {
            ok++;
            if (g.fr[i].n_flip > 0)
                flips++;
            if (g.fr[i].n_slip > 0)
                slips++;
        }
    }
    printf("ablation %s mode=%d OK* %d flipped=%d slipped=%d\n",
           name, mode, ok, flips, slips);
    *ok_out = ok;
    if (flip_out)
        *flip_out = flips;
    if (slip_out)
        *slip_out = slips;
    demod_grab_free(&g);
    return 0;
}

int main(void)
{
    int both = 0;
    int coh = 0;
    int diff = 0;
    int flips = 0;
    int slips = 0;
    int rc;

    rc = count_ok("224k_2102.wav", ECZAS_DEMOD_BOTH, &both, &flips, &slips);
    if (rc == 77)
        return 77;
    CHECK(count_ok("224k_2102.wav", ECZAS_DEMOD_COHERENT, &coh, NULL, NULL) == 0);
    CHECK(count_ok("224k_2102.wav", ECZAS_DEMOD_DIFFERENTIAL, &diff, NULL, NULL) == 0);
    CHECK(both >= 36);
    printf("224k_2102 both=%d coherent=%d differential=%d flipped=%d slipped=%d\n",
           both, coh, diff, flips, slips);

    rc = count_ok("224k_1836.wav", ECZAS_DEMOD_BOTH, &both, &flips, &slips);
    if (rc == 77)
        return 77;
    CHECK(count_ok("224k_1836.wav", ECZAS_DEMOD_COHERENT, &coh, NULL, NULL) == 0);
    CHECK(count_ok("224k_1836.wav", ECZAS_DEMOD_DIFFERENTIAL, &diff, NULL, NULL) == 0);
    CHECK(both >= 3);
    printf("224k_1836 both=%d coherent=%d differential=%d flipped=%d slipped=%d\n",
           both, coh, diff, flips, slips);

    return check_summary("demod_mode_ablation");
}
