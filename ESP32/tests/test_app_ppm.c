#include "check.h"

#include "eczas_app/timekeeper.h"

#include <math.h>
#include <stdint.h>

/* Feed a straight line: posix = posix0 + slope * local.
 * Local clock fast by `ppm` => slope = 1 / (1 + ppm * 1e-6).
 */
static void fill_line(eczas_tk_t *tk, double ppm, int n, int64_t step_us)
{
    int i;
    double slope = 1.0 / (1.0 + ppm * 1.0e-6);
    int64_t posix0 = 1700000000LL * 1000000LL;

    eczas_tk_init(tk);
    for (i = 0; i < n; i++) {
        int64_t local = (int64_t)i * step_us;
        int64_t posix = posix0 + (int64_t)llround(slope * (double)local);
        eczas_tk_add_point(tk, local, posix);
    }
}

int main(void)
{
    eczas_tk_t tk;
    int64_t err = 0;
    int64_t now;
    double ppm;

    eczas_tk_init(&tk);
    CHECK_NEAR(eczas_tk_ppm(&tk), 0.0, 1e-12);
    CHECK_NEAR(eczas_tk_slope(&tk), 1.0, 1e-12);
    CHECK_NEAR(eczas_tk_ppm(NULL), 0.0, 1e-12);
    CHECK_NEAR(eczas_tk_slope(NULL), 1.0, 1e-12);

    fill_line(&tk, 0.0, 40, 3000000LL);
    now = 39 * 3000000LL;
    CHECK(eczas_tk_apply(&tk, now, 1, &err) == 1);
    CHECK_NEAR(eczas_tk_ppm(&tk), 0.0, 0.5);
    CHECK_NEAR(eczas_tk_slope(&tk), 1.0, 1e-6);

    fill_line(&tk, 30.0, 80, 3000000LL);
    now = 79 * 3000000LL;
    CHECK(eczas_tk_apply(&tk, now, 1, &err) == 1);
    ppm = eczas_tk_ppm(&tk);
    CHECK_NEAR(ppm, 30.0, 1.0);
    CHECK(eczas_tk_slope(&tk) < 1.0);

    fill_line(&tk, -25.0, 80, 3000000LL);
    now = 79 * 3000000LL;
    CHECK(eczas_tk_apply(&tk, now, 1, &err) == 1);
    CHECK_NEAR(eczas_tk_ppm(&tk), -25.0, 1.0);
    CHECK(eczas_tk_slope(&tk) > 1.0);

    /* Clamp: 400 ppm requested, model slope limited to ±200 ppm. */
    fill_line(&tk, 400.0, 80, 3000000LL);
    now = 79 * 3000000LL;
    CHECK(eczas_tk_apply(&tk, now, 1, &err) == 1);
    ppm = eczas_tk_ppm(&tk);
    CHECK(ppm > 190.0 && ppm < 210.0);

    CHECK(eczas_tk_ppm_unc(&tk) >= 0.0);
    CHECK(eczas_tk_ppm_unc(NULL) == 0.0);

    /* A straight line quantized to 1 us has a small fit uncertainty.
     * Adding a repeating residual must make that uncertainty larger.
     */
    {
        double quiet;
        double noisy;
        int i;
        fill_line(&tk, 12.0, 80, 3000000LL);
        now = 79 * 3000000LL;
        CHECK(eczas_tk_apply(&tk, now, 1, &err) == 1);
        quiet = eczas_tk_ppm_unc(&tk);
        CHECK(quiet < 1.0);
        eczas_tk_init(&tk);
        for (i = 0; i < 80; i++) {
            int64_t local = (int64_t)i * 3000000LL;
            double slope = 1.0 / (1.0 + 12.0e-6);
            int64_t posix = 1700000000LL * 1000000LL
                + (int64_t)llround(slope * (double)local)
                + ((i & 1) ? 40 : -40);
            eczas_tk_add_point(&tk, local, posix);
        }
        CHECK(eczas_tk_apply(&tk, now, 1, &err) == 1);
        noisy = eczas_tk_ppm_unc(&tk);
        CHECK(noisy > quiet);
        CHECK(noisy > 0.0);
    }

    /* Two close points: not enough span, keep slope 1 / ppm 0. */
    eczas_tk_init(&tk);
    eczas_tk_add_point(&tk, 0, 1700000000LL * 1000000LL);
    eczas_tk_add_point(&tk, 100, 1700000000LL * 1000000LL + 100);
    CHECK(eczas_tk_apply(&tk, 100, 1, &err) == 1);
    CHECK_NEAR(eczas_tk_ppm(&tk), 0.0, 1e-9);

    return check_summary("app_ppm");
}
