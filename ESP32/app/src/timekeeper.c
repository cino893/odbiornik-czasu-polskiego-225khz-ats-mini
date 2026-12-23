#include "eczas_app/timekeeper.h"

#include <math.h>
#include <string.h>

#define TK_WINDOW_NS (2LL * 3600LL * 1000000000LL)
#define TK_SANITY_NS 50000000.0
#define TK_SLEW_NS_PER_S 10000000.0
#define TK_PPM 200e-6

static int64_t ns_from_us(int64_t us)
{
    return us * 1000LL;
}

static int64_t us_from_ns(int64_t ns)
{
    if (ns >= 0)
        return (ns + 500LL) / 1000LL;
    return -((-ns + 500LL) / 1000LL);
}

void eczas_tk_init(eczas_tk_t *tk)
{
    memset(tk, 0, sizeof *tk);
    tk->model_slope = 1.0;
    tk->out_slope = 1.0;
}

void eczas_tk_clear_points(eczas_tk_t *tk)
{
    tk->n = 0;
}

void eczas_tk_add_point_ns(eczas_tk_t *tk, int64_t local_ns, int64_t posix_ns)
{
    if (tk->n >= ECZAS_TK_MAX_POINTS) {
        memmove(&tk->pt[0], &tk->pt[1],
                (size_t)(ECZAS_TK_MAX_POINTS - 1) * sizeof tk->pt[0]);
        tk->n = ECZAS_TK_MAX_POINTS - 1;
    }
    tk->pt[tk->n].local_ns = local_ns;
    tk->pt[tk->n].posix_ns = posix_ns;
    tk->n++;
}

void eczas_tk_add_point(eczas_tk_t *tk, int64_t local_us, int64_t posix_us)
{
    eczas_tk_add_point_ns(tk, ns_from_us(local_us), ns_from_us(posix_us));
}

/* POSIX stays int64. Only the offset from the reference is a double, and
 * that offset is at most the two-hour window, so the nanosecond is exact. */
static int64_t line_at(int64_t posix_at_ref, double slope, int64_t ref_local,
                       int64_t local)
{
    return posix_at_ref + (int64_t)llround(slope * (double)(local - ref_local));
}

static int64_t model_at(const eczas_tk_t *tk, int64_t local)
{
    return line_at(tk->model_posix_at_ref, tk->model_slope, tk->model_ref_local,
                   local);
}

static int64_t out_base(const eczas_tk_t *tk, int64_t local)
{
    return line_at(tk->out_posix_at_ref, tk->out_slope, tk->out_ref_local, local);
}

static double slew_add(const eczas_tk_t *tk, int64_t local)
{
    double dt;
    double add;

    if (!tk->slew || local <= tk->slew_from)
        return 0.0;
    if (local >= tk->slew_end)
        return tk->slew_full;
    dt = (double)(local - tk->slew_from);
    add = dt / 1.0e9 * TK_SLEW_NS_PER_S;
    if (tk->slew_full >= 0.0) {
        if (add > tk->slew_full)
            add = tk->slew_full;
    } else {
        add = -add;
        if (add < tk->slew_full)
            add = tk->slew_full;
    }
    return add;
}

static int64_t applied_at(const eczas_tk_t *tk, int64_t local)
{
    if (tk->slew && local >= tk->slew_end) {
        int64_t y = out_base(tk, tk->slew_end) + (int64_t)llround(tk->slew_full);
        return y + (int64_t)llround(tk->out_slope * (double)(local - tk->slew_end));
    }
    return out_base(tk, local) + (int64_t)llround(slew_add(tk, local));
}

void eczas_tk_service(eczas_tk_t *tk, int64_t now_local)
{
    eczas_tk_service_ns(tk, ns_from_us(now_local));
}

void eczas_tk_service_ns(eczas_tk_t *tk, int64_t now_local)
{
    int64_t y;

    if (!tk->slew || now_local < tk->slew_end)
        return;
    y = out_base(tk, tk->slew_end) + (int64_t)llround(tk->slew_full);
    tk->out_ref_local = tk->slew_end;
    tk->out_posix_at_ref = y;
    tk->slew = 0;
    tk->slew_full = 0.0;
}

static void copy_model_to_out(eczas_tk_t *tk)
{
    tk->out_have = 1;
    tk->out_slope = tk->model_slope;
    tk->out_posix_at_ref = tk->model_posix_at_ref;
    tk->out_ref_local = tk->model_ref_local;
    tk->slew = 0;
    tk->slew_full = 0.0;
}

/* Caller guarantees n > 0. */
static int64_t newest_local(const eczas_tk_t *tk)
{
    int64_t newest = tk->pt[0].local_ns;
    int i;

    for (i = 1; i < tk->n; i++) {
        if (tk->pt[i].local_ns > newest)
            newest = tk->pt[i].local_ns;
    }
    return newest;
}

static int fit(eczas_tk_t *tk)
{
    int i;
    int64_t newest;
    int64_t oldest_ok;
    int64_t ref_local = 0;
    int64_t ref_posix = 0;
    int have_ref = 0;
    double sw = 0.0, sx = 0.0, sy = 0.0;
    double mx, my, sxx = 0.0, sxy = 0.0;
    double slope;
    const double lo = 1.0 - TK_PPM;
    const double hi = 1.0 + TK_PPM;

    if (tk->n <= 0)
        return -1;

    newest = newest_local(tk);
    oldest_ok = newest - TK_WINDOW_NS;
    for (i = 0; i < tk->n; i++) {
        double x, y;
        if (tk->pt[i].local_ns < oldest_ok)
            continue;
        if (!have_ref) {
            ref_local = tk->pt[i].local_ns;
            ref_posix = tk->pt[i].posix_ns;
            have_ref = 1;
        }
        /* Subtract the integer reference before any sum. Absolute POSIX
         * nanoseconds are about 1.8e18 and do not fit in a double. */
        x = (double)(tk->pt[i].local_ns - ref_local);
        y = (double)(tk->pt[i].posix_ns - ref_posix);
        sw += 1.0;
        sx += x;
        sy += y;
    }
    if (sw < 1.0)
        return -1;
    mx = sx / sw;
    my = sy / sw;
    for (i = 0; i < tk->n; i++) {
        double dx, dy;
        if (tk->pt[i].local_ns < oldest_ok)
            continue;
        dx = (double)(tk->pt[i].local_ns - ref_local) - mx;
        dy = (double)(tk->pt[i].posix_ns - ref_posix) - my;
        sxx += dx * dx;
        sxy += dx * dy;
    }
    if (sxx < 1.0e12) {
        /* Points sit on top of each other: keep the previous rate.
         * 1e12 ns^2 is the old 1e6 us^2 span, scaled by 1000^2. */
        slope = tk->model_have ? tk->model_slope : 1.0;
    } else {
        slope = sxy / sxx;
    }
    if (slope < lo)
        slope = lo;
    if (slope > hi)
        slope = hi;

    tk->slope_unc = 1.0;
    tk->ppm_unc = 0.0;
    if (sw >= 3.0 && sxx >= 1.0e12) {
        double sse = 0.0;
        double sigma;
        double slope_se;
        for (i = 0; i < tk->n; i++) {
            double dx, dy, resid;
            if (tk->pt[i].local_ns < oldest_ok)
                continue;
            dx = (double)(tk->pt[i].local_ns - ref_local) - mx;
            dy = (double)(tk->pt[i].posix_ns - ref_posix) - my;
            resid = dy - slope * dx;
            sse += resid * resid;
        }
        sigma = sqrt(sse / (sw - 2.0));
        slope_se = sigma / sqrt(sxx);
        /* The demodulator reports t0 from a line through recent frames, so
         * neighbouring residuals are correlated. Lag-1 autocorrelation
         * inflates the slope uncertainty. Negative correlation does not
         * shrink it. This is still a fit estimate, not a hardware measurement. */
        {
            double cross = 0.0;
            double var = 0.0;
            double prev = 0.0;
            int have_prev = 0;
            double rho;
            for (i = 0; i < tk->n; i++) {
                double dx, dy, resid;
                if (tk->pt[i].local_ns < oldest_ok)
                    continue;
                dx = (double)(tk->pt[i].local_ns - ref_local) - mx;
                dy = (double)(tk->pt[i].posix_ns - ref_posix) - my;
                resid = dy - slope * dx;
                var += resid * resid;
                if (have_prev)
                    cross += prev * resid;
                prev = resid;
                have_prev = 1;
            }
            if (var > 0.0) {
                rho = cross / var;
                if (rho > 0.95)
                    rho = 0.95;
                if (rho > 0.0)
                    slope_se *= sqrt((1.0 + rho) / (1.0 - rho));
            }
        }
        tk->slope_unc = slope_se;
        if (slope > 0.0)
            tk->ppm_unc = slope_se * 1.0e6 / (slope * slope);
    }

    tk->model_have = 1;
    tk->model_slope = slope;
    tk->model_ref_local = newest;
    tk->model_posix_at_ref = ref_posix
        + (int64_t)llround(my + slope * ((double)(newest - ref_local) - mx));
    return 0;
}

int eczas_tk_apply(eczas_tk_t *tk, int64_t now_local, int force_step, int64_t *err_us)
{
    int64_t err_ns = 0;
    int rc = eczas_tk_apply_ns(tk, ns_from_us(now_local), force_step, &err_ns);

    if (err_us)
        *err_us = us_from_ns(err_ns);
    return rc;
}

int eczas_tk_apply_ns(eczas_tk_t *tk, int64_t now_local, int force_step, int64_t *err_ns)
{
    int64_t out_now, model_now;
    double err;

    if (fit(tk) != 0)
        return -1;

    eczas_tk_service_ns(tk, now_local);

    if (!tk->out_have || force_step) {
        copy_model_to_out(tk);
        tk->settled = 0;
        tk->updates = 0;
        if (err_ns)
            *err_ns = 0;
        return 1;
    }

    out_now = applied_at(tk, now_local);
    model_now = model_at(tk, now_local);
    err = (double)(model_now - out_now);
    if (err_ns)
        *err_ns = model_now - out_now;

    if (err > TK_SANITY_NS || err < -TK_SANITY_NS) {
        copy_model_to_out(tk);
        tk->settled = 0;
        tk->updates = 0;
        return 1;
    }

    tk->updates++;
    /* Fast start: follow the fitted slope and pull phase at up to 10 ms/s,
     * still without a step. The 3 ns/s limit applies only after that. */
    if (!tk->settled) {
        /* Close half the phase error over the interval since the last
         * update. A fixed 3 s horizon oscillates when frames are 6 s apart
         * and overshoots when a gap is longer, which walks 1PPS past 1 ms. */
        double elapsed_s = (double)(now_local - tk->out_ref_local) / 1.0e9;
        double rate;
        const double lim = 10000000.0; /* 10 ms/s */

        if (elapsed_s < 1.0)
            elapsed_s = 1.0;
        rate = err / (2.0 * elapsed_s);

        if (rate > lim)
            rate = lim;
        if (rate < -lim)
            rate = -lim;
        tk->out_slope = tk->model_slope + rate * 1.0e-9;
        tk->out_ref_local = now_local;
        tk->out_posix_at_ref = out_now;
        tk->slew = 0;
        tk->slew_full = 0.0;
        /* Stay in the fast start until the window is long enough for the
         * slope to be known. Twenty updates and one small error settled
         * while the model slope was still moving. */
        {
            int64_t oldest = tk->pt[0].local_ns;
            int64_t newest = tk->pt[0].local_ns;
            int i;
            for (i = 1; i < tk->n; i++) {
                if (tk->pt[i].local_ns < oldest)
                    oldest = tk->pt[i].local_ns;
                if (tk->pt[i].local_ns > newest)
                    newest = tk->pt[i].local_ns;
            }
            if (newest - oldest >= 600LL * 1000000000LL
                && tk->slope_unc <= 1.0e-7
                && err < 1000.0 && err > -1000.0)
                tk->settled = 1;
        }
        return 0;
    }

    /* Steady state: close the phase error against the model, not against
     * the previous output slope. The time constant is at least 60 s and
     * at least four update intervals, and the correction stays within
     * 3 ns per second. */
    {
        double elapsed_s = (double)(now_local - tk->out_ref_local) / 1.0e9;
        double tau;
        double corr;
        const double lim = 3.0; /* ns per second */

        if (elapsed_s < 1.0)
            elapsed_s = 1.0;
        tau = 4.0 * elapsed_s;
        if (tau < 60.0)
            tau = 60.0;
        corr = err / tau;
        if (corr > lim)
            corr = lim;
        if (corr < -lim)
            corr = -lim;
        {
            /* Stay within 3 ns/s of the model, and do not move the output
             * slope by more than 3 ns/s from the line already running.
             * The second limit keeps the existing one-second phase check. */
            double want = tk->model_slope + corr * 1.0e-9;
            double lo = tk->model_slope - 3.0e-9;
            double hi = tk->model_slope + 3.0e-9;
            double step_lo = tk->out_slope - 3.0e-9;
            double step_hi = tk->out_slope + 3.0e-9;

            if (step_lo > lo)
                lo = step_lo;
            if (step_hi < hi)
                hi = step_hi;
            if (lo > hi) {
                lo = tk->model_slope - 3.0e-9;
                hi = tk->model_slope + 3.0e-9;
            }
            if (want < lo)
                want = lo;
            if (want > hi)
                want = hi;
            tk->out_slope = want;
        }
        tk->out_ref_local = now_local;
        tk->out_posix_at_ref = out_now;
        tk->slew = 0;
        tk->slew_full = 0.0;
    }
    return 0;
}

int eczas_tk_have(const eczas_tk_t *tk)
{
    return tk->out_have;
}

double eczas_tk_slope(const eczas_tk_t *tk)
{
    if (!tk || !tk->model_have || tk->model_slope <= 0.0)
        return 1.0;
    return tk->model_slope;
}

double eczas_tk_ppm(const eczas_tk_t *tk)
{
    double slope;

    if (!tk || !tk->model_have)
        return 0.0;
    slope = eczas_tk_slope(tk);
    /* Local clock fast => POSIX advances slower per local ns => slope < 1. */
    return (1.0 / slope - 1.0) * 1.0e6;
}

double eczas_tk_ppm_unc(const eczas_tk_t *tk)
{
    if (!tk || !tk->model_have || !(tk->ppm_unc > 0.0) || !isfinite(tk->ppm_unc))
        return 0.0;
    return tk->ppm_unc;
}

int64_t eczas_tk_window_oldest_posix_us(const eczas_tk_t *tk)
{
    int64_t oldest_ok;
    int64_t best = INT64_MAX;
    int i;

    if (tk->n <= 0)
        return INT64_MIN;
    oldest_ok = newest_local(tk) - TK_WINDOW_NS;
    for (i = 0; i < tk->n; i++) {
        if (tk->pt[i].local_ns >= oldest_ok && tk->pt[i].posix_ns < best)
            best = tk->pt[i].posix_ns;
    }
    return us_from_ns(best);
}

void eczas_tk_shift_local_ns(eczas_tk_t *tk, int64_t delta_ns)
{
    int i;

    if (!tk || delta_ns == 0)
        return;
    for (i = 0; i < tk->n; i++)
        tk->pt[i].local_ns += delta_ns;
    tk->model_ref_local += delta_ns;
    tk->out_ref_local += delta_ns;
    tk->slew_from += delta_ns;
    tk->slew_end += delta_ns;
}

void eczas_tk_shift_local(eczas_tk_t *tk, int64_t delta_us)
{
    eczas_tk_shift_local_ns(tk, ns_from_us(delta_us));
}

int64_t eczas_tk_model_posix_ns(const eczas_tk_t *tk, int64_t local_ns)
{
    if (!tk->model_have)
        return 0;
    return model_at(tk, local_ns);
}

int64_t eczas_tk_model_posix_us(const eczas_tk_t *tk, int64_t local_us)
{
    return us_from_ns(eczas_tk_model_posix_ns(tk, ns_from_us(local_us)));
}

int64_t eczas_tk_applied_posix_ns(const eczas_tk_t *tk, int64_t local_ns)
{
    if (!tk->out_have)
        return 0;
    return applied_at(tk, local_ns);
}

int64_t eczas_tk_applied_posix_us(const eczas_tk_t *tk, int64_t local_us)
{
    return us_from_ns(eczas_tk_applied_posix_ns(tk, ns_from_us(local_us)));
}

int64_t eczas_tk_local_for_posix_us(const eczas_tk_t *tk, int64_t posix_us)
{
    int64_t posix_ns;
    int64_t local;
    double guess;

    if (!tk->out_have || tk->out_slope == 0.0)
        return 0;

    posix_ns = ns_from_us(posix_us);
    guess = (double)tk->out_ref_local
        + (double)(posix_ns - tk->out_posix_at_ref) / tk->out_slope;
    local = (int64_t)llround(guess);

    if (!tk->slew)
        return us_from_ns(local);

    /* Slew bends the line. Search a wide bracket around the linear guess. */
    {
        int64_t lo = local - 2000000000LL;
        int64_t hi = local + 2000000000LL;
        int guard = 0;

        while (applied_at(tk, lo) > posix_ns && guard++ < 40)
            lo -= 1000000000LL;
        guard = 0;
        while (applied_at(tk, hi) < posix_ns && guard++ < 40)
            hi += 1000000000LL;
        while (hi - lo > 1) {
            int64_t mid = lo + (hi - lo) / 2;
            if (applied_at(tk, mid) < posix_ns)
                lo = mid;
            else
                hi = mid;
        }
        return us_from_ns(hi);
    }
}
