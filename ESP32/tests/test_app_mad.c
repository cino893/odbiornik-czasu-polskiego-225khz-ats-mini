#include "check.h"

#include "eczas_app/app.h"
#include "hal_host.h"

#include "eczas/frame.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* R2. Six hours, one frame every 3 s, 21 us white noise. A median/MAD
 * reject must not clear the fit. The only EVT,STEP is the first lock.
 * The second pass averages the noise over 16 frames, as the demodulator
 * grid does. Host simulation, not a radio measurement.
 */

#define FS 8000.0
#define SIGMA_US 21.0

static uint32_t rng_state = 1;

static double rng_uniform(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return ((rng_state >> 8) + 0.5) / 16777216.0;
}

static double rng_gauss(void)
{
    double u = rng_uniform();
    double v = rng_uniform();

    if (u < 1.0e-12)
        u = 1.0e-12;
    return SIGMA_US * sqrt(-2.0 * log(u)) * cos(6.283185307179586 * v);
}

static int count_steps(const eczas_hal_host_t *host)
{
    size_t i;
    int n = 0;

    for (i = 0; i < eczas_hal_host_nevents(host); i++) {
        const eczas_host_evt_t *e = eczas_hal_host_event(host, i);
        if (e->kind == ECZAS_HOST_EVT_DIAG && e->text && strstr(e->text, "EVT,STEP"))
            n++;
    }
    return n;
}

static void run_noise(int averaged)
{
    eczas_hal_host_t host;
    eczas_hal_t hal;
    eczas_app_config_t cfg;
    eczas_app_t *app;
    const int64_t start = 1796034600LL;
    const int frames = 6 * 3600 / 3;
    double hist[16];
    int hist_n = 0;
    int k;
    int steps;

    rng_state = averaged ? 7u : 3u;
    memset(hist, 0, sizeof hist);
    eczas_hal_host_init(&host, FS);
    eczas_hal_host_bind(&host, &hal);
    eczas_app_config_init(&cfg);
    app = calloc(1, sizeof *app);
    CHECK(app != NULL);
    CHECK(eczas_app_init(app, &cfg, &hal) == 0);
    eczas_hal_host_attach(&host, app);

    for (k = 0; k < frames; k++) {
        eczas_demod_frame_t fr;
        eczas_time_fields_t f;
        double noise = rng_gauss();
        double used = noise;
        double sample;
        int64_t unix_sec = start + (int64_t)k * 3;

        if (averaged) {
            double sum = 0.0;
            int i;
            hist[hist_n % 16] = noise;
            hist_n++;
            for (i = 0; i < 16 && i < hist_n; i++)
                sum += hist[i];
            used = sum / (double)(hist_n < 16 ? hist_n : 16);
        }

        memset(&f, 0, sizeof f);
        f.n3 = (uint32_t)((unix_sec - ECZAS_UNIX_EPOCH) / 3);
        f.tz = 1;
        memset(&fr, 0, sizeof fr);
        eczas_frame_encode(&f, fr.bytes);
        sample = ((double)k * 3.0 + used * 1.0e-6) * FS;
        fr.t0_q16 = (int64_t)llround(sample * 65536.0);
        fr.D_deg = 36.0f;
        fr.cnr_db = 30.0f;
        fr.detector = ECZAS_DET_COHERENT;
        eczas_hal_host_advance(&host, (int64_t)llround(sample));
        eczas_app_on_frame(app, &fr);
    }

    steps = count_steps(&host);
    printf("mad %s: steps %d fix %d\n", averaged ? "avg16" : "white",
           steps, eczas_app_fix(app));
    CHECK(eczas_app_fix(app) == 1);
    CHECK(steps == 1);

    eczas_hal_host_free(&host);
    free(app);
}

int main(void)
{
    run_noise(0);
    run_noise(1);
    return check_summary("app_mad");
}
