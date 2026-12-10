/* SentinelLog - EWMA / z-score anomaly detector. MIT License. */
#include "ewma.h"
#include <math.h>

void sl_ewma_init(sl_ewma *d, double alpha, double z_on, double z_off, uint32_t warmup) {
    d->alpha = alpha; d->z_on = z_on; d->z_off = z_off; d->warmup = warmup;
    d->min_std = 1e-3;
    d->mean = 0.0; d->var = 0.0; d->n = 0; d->in_alarm = 0;
    d->n_invalid = 0;
}

sl_ewma_event sl_ewma_update(sl_ewma *d, double x, double *z_out) {
    double sd, z, diff;
    sl_ewma_event ev = SL_EV_NONE;

    /* Reject NaN/Inf before touching state: one bad sample would otherwise
     * poison mean/var forever (NaN propagates and fabs(NaN) >= z_on is false,
     * so the detector would go silently blind). */
    if (!isfinite(x)) {
        if (z_out) *z_out = NAN;
        if (d->n_invalid < 0xFFFFFFFFu) d->n_invalid++;
        return SL_EV_NONE;
    }
    if (d->n == 0) {
        d->mean = x; d->var = 0.0; d->n = 1;
        if (z_out) *z_out = 0.0;
        return SL_EV_NONE;
    }
    sd = sqrt(d->var);
    if (sd < d->min_std) sd = d->min_std;
    z = (x - d->mean) / sd;
    if (z_out) *z_out = z;

    if (d->n >= d->warmup) {
        if (!d->in_alarm && fabs(z) >= d->z_on) { d->in_alarm = 1; ev = SL_EV_ALARM; }
        else if (d->in_alarm && fabs(z) < d->z_off) { d->in_alarm = 0; ev = SL_EV_CLEAR; }
    }
    /* Update the baseline only when not in alarm (freeze during excursions). */
    if (!d->in_alarm) {
        diff = x - d->mean;
        d->mean += d->alpha * diff;
        d->var = (1.0 - d->alpha) * (d->var + d->alpha * diff * diff);
    }
    if (d->n < 0xFFFFFFFFu) d->n++;
    return ev;
}
