#include "check.h"

#include "eczas_app/timekeeper.h"

#include <stdint.h>

/* Ideal line in nanoseconds: posix = posix0 + local.
 * 2400 points, 3 s apart, must stay within 1 ns of that line.
 * The same fit is repeated for 2026 and 2100 so the result cannot
 * depend on the absolute POSIX epoch.
 */
static void check_epoch(int64_t unix0)
{
    eczas_tk_t tk;
    int i;
    int64_t posix0 = unix0 * 1000000000LL;
    int64_t step = 3000000000LL;
    int64_t err = 0;
    int64_t now;

    eczas_tk_init(&tk);
    for (i = 0; i < 2400; i++) {
        int64_t local = (int64_t)i * step;
        eczas_tk_add_point_ns(&tk, local, posix0 + local);
    }
    now = 2399 * step;
    CHECK(eczas_tk_apply(&tk, now / 1000, 1, &err) == 1);
    for (i = 0; i < 2400; i++) {
        int64_t local = (int64_t)i * step + 250; /* 250 ns past the sample */
        int64_t got = eczas_tk_model_posix_ns(&tk, local);
        int64_t want = posix0 + local;
        int64_t d = got - want;
        if (d < 0)
            d = -d;
        CHECK(d < 1);
    }
}

int main(void)
{
    check_epoch(1767225600LL); /* 2026-01-01 */
    check_epoch(4102444800LL); /* 2100-01-01 */
    return check_summary("app_tk_ns");
}
