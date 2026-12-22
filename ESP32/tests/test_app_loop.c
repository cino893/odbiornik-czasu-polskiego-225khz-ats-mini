#include "check.h"

#include "eczas_app/timekeeper.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>

/* R1. After the slow loop is in charge, the correction stays within
 * 3 ns/s of the fitted model. Eight hours, local clock 5 ppm fast,
 * white frame noise. These checks fail on the loop that limits only
 * the change of slope from one update to the next.
 *
 * Host simulation, not a radio measurement.
 */

#define PPM 5.0

static uint32_t rng_state = 1;

static double rng_uniform(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return ((rng_state >> 8) + 0.5) / 16777216.0;
}

static double rng_gauss(double sigma_ns)
{
    double u = rng_uniform();
    double v = rng_uniform();

    if (u < 1.0e-12)
        u = 1.0e-12;
    return sigma_ns * sqrt(-2.0 * log(u)) * cos(6.283185307179586 * v);
}

static void run_case(double sigma_ns, int64_t step_s, int ideal)
{
    eczas_tk_t tk;
    int64_t step = step_s * 1000000000LL;
    int64_t duration = 8LL * 3600LL * 1000000000LL;
    int64_t hour = 3600LL * 1000000000LL;
    int64_t posix0 = 1767225600LL * 1000000000LL;
    double slope = 1.0 / (1.0 + PPM * 1.0e-6);
    int64_t local;
    int settled_seen = 0;
    int64_t settled_at = 0;
    double max_corr = 0.0;
    int64_t max_dev_after_hour = 0;
    int64_t early_dev = 0;
    int64_t late_dev = 0;
    int n = 0;

    rng_state = 1u + (uint32_t)(sigma_ns) + (uint32_t)step_s;
    eczas_tk_init(&tk);
    for (local = 0; local <= duration; local += step) {
        int64_t obs = local + (int64_t)llround(rng_gauss(sigma_ns));
        int64_t posix = posix0 + (int64_t)llround(slope * (double)local);
        int64_t err = 0;
        int rc;
        int was_settled = tk.settled;

        eczas_tk_add_point_ns(&tk, obs, posix);
        rc = eczas_tk_apply_ns(&tk, obs, n == 0 ? 1 : 0, &err);
        CHECK(rc >= 0);
        n++;
        if (!was_settled || !tk.settled)
            continue;
        if (!settled_seen) {
            settled_seen = 1;
            settled_at = local;
        }
        {
            double corr = tk.out_slope - tk.model_slope;
            if (corr < 0.0)
                corr = -corr;
            if (corr > max_corr)
                max_corr = corr;
        }
        if (local >= hour) {
            int64_t dev = eczas_tk_applied_posix_ns(&tk, obs)
                - eczas_tk_model_posix_ns(&tk, obs);
            if (dev < 0)
                dev = -dev;
            if (dev > max_dev_after_hour)
                max_dev_after_hour = dev;
        }
        if (ideal && local >= hour && local < 2 * hour) {
            int64_t dev = eczas_tk_applied_posix_ns(&tk, obs)
                - eczas_tk_model_posix_ns(&tk, obs);
            if (dev < 0)
                dev = -dev;
            if (dev > early_dev)
                early_dev = dev;
        }
        if (ideal && local >= 7 * hour) {
            int64_t dev = eczas_tk_applied_posix_ns(&tk, obs)
                - eczas_tk_model_posix_ns(&tk, obs);
            if (dev < 0)
                dev = -dev;
            if (dev > late_dev)
                late_dev = dev;
        }
    }

    printf("loop sigma %.0f ns step %lld s: settled %d corr %.3f ns/s dev %lld ns\n",
           sigma_ns, (long long)step_s, settled_seen, max_corr * 1.0e9,
           (long long)max_dev_after_hour);
    CHECK(settled_seen);
    CHECK(settled_at > 0);
    CHECK(max_corr <= 3.0e-9 + 1.0e-15);
    if (ideal) {
        CHECK(late_dev <= early_dev + 2);
        CHECK(late_dev <= 5);
    }
}

int main(void)
{
    run_case(21000.0, 3, 0);
    run_case(21000.0, 6, 0);
    run_case(21000.0, 60, 0);
    run_case(43000.0, 3, 0);
    run_case(43000.0, 6, 0);
    run_case(43000.0, 60, 0);
    run_case(0.0, 60, 1);
    return check_summary("app_loop");
}
