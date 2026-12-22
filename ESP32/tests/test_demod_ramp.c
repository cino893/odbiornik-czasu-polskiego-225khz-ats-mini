#include "test_demod_util.h"

/* The transmitter may use a phase ramp other than the 1 / 10 / 19 ms
 * bank. After the edge fit has settled, t0 stays within 0.2 ms at
 * CNR 45 dB. The default 19 ms ramp is held to that bar from the first
 * frame, which is the bar demod_clean already uses at CNR 30 dB. */

enum { SECONDS = 120, SETTLE = 12 };

static void one(double ramp, int skip, double bar_ms)
{
    eczas_synth_config_t sc;
    eczas_truth_t tr;
    demod_grab_t g;
    int i;
    int seen = 0;
    int n = 0;
    int ok = 0;
    double max_ms = 0.0;

    demod_base(&sc, 8000.0, (double)SECONDS, 45.0);
    sc.ramp_ms = ramp;
    CHECK(demod_grab_init(&g, 80) == 0);
    memset(&tr, 0, sizeof tr);
    CHECK(demod_run(&sc, ECZAS_DEMOD_BOTH, 0.0f, &g, &tr) == 0);

    for (i = 0; i < (int)tr.n_frames; i++) {
        int j;
        int64_t unix_sec = 0;
        double ms;

        if (tr.frames[i].type != ECZAS_TRUTH_TIME)
            continue;
        seen++;
        if (seen <= skip)
            continue;
        n++;
        j = demod_find(&g, tr.frames[i].t0_q16, sc.fs, 5.0);
        if (j < 0)
            continue;
        ms = fabs((double)(g.fr[j].t0_q16 - tr.frames[i].t0_q16)
            / 65536.0 / sc.fs * 1.0e3);
        if (ms > max_ms)
            max_ms = ms;
        if (!g.fr[j].foreign && demod_ok_star(g.fr[j].bytes, &unix_sec)
            && unix_sec == tr.frames[i].unix_sec && ms <= bar_ms)
            ok++;
    }
    printf("ramp %.0f ms: time %d/%d max|dt| %.3f ms\n", ramp, ok, n, max_ms);
    CHECK(n >= 16);
    CHECK(ok == n);
    CHECK(max_ms <= bar_ms);
    demod_grab_free(&g);
    eczas_truth_free(&tr);
}

int main(void)
{
    static const double ramps[] = { 5.0, 8.0, 10.0, 12.0, 15.0, 17.0, 19.0 };
    int i;

    one(19.0, 0, 0.2);
    for (i = 0; i < (int)(sizeof ramps / sizeof ramps[0]); i++)
        one(ramps[i], SETTLE, 0.2);
    return check_summary("demod_ramp");
}
