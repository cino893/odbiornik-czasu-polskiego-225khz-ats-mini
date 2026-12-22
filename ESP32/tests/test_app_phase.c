#include "check.h"

#include "eczas_app/timekeeper.h"

#include <stdint.h>

/* After the fast start has settled, a 20 us model shift must not step the
 * output. One second later the output may have moved by at most 3 ns from
 * the line it was already following.
 */
int main(void)
{
    eczas_tk_t tk;
    int i;
    int64_t posix0 = 1767225600LL * 1000000000LL;
    int64_t step = 3000000000LL;
    int64_t now;
    int64_t before;
    int64_t after;
    int64_t later;
    int64_t moved;
    int64_t err = 0;

    eczas_tk_init(&tk);
    /* 10 min at 3 s is the shortest window the slow loop now waits for. */
    for (i = 0; i < 220; i++) {
        int64_t local = (int64_t)i * step;
        eczas_tk_add_point_ns(&tk, local, posix0 + local);
        now = local;
        CHECK(eczas_tk_apply_ns(&tk, now, i == 0 ? 1 : 0, &err) >= 0);
    }
    CHECK(tk.settled == 1);
    before = eczas_tk_applied_posix_ns(&tk, now);

    eczas_tk_add_point_ns(&tk, now + step, posix0 + now + step + 20000);
    CHECK(eczas_tk_apply_ns(&tk, now + step, 0, &err) == 0);
    after = eczas_tk_applied_posix_ns(&tk, now + step);
    CHECK(after == before + step);

    later = eczas_tk_applied_posix_ns(&tk, now + step + 1000000000LL);
    moved = later - (after + 1000000000LL);
    if (moved < 0)
        moved = -moved;
    CHECK(moved <= 3);

    return check_summary("app_phase");
}
