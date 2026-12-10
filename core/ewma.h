/* SentinelLog - EWMA / z-score anomaly detector. Portable C99, no allocation. MIT License. */
#ifndef SL_EWMA_H
#define SL_EWMA_H
#include <stdint.h>

typedef struct {
    double alpha;      /* smoothing factor, 0 < alpha <= 1 (e.g. 0.05) */
    double z_on;       /* raise alarm when |z| >= z_on (e.g. 4.0) */
    double z_off;      /* clear alarm when |z| < z_off (hysteresis, e.g. 2.0) */
    uint32_t warmup;   /* samples before alarms are allowed (e.g. 50) */
    double min_std;    /* floor on std dev to avoid divide-by-zero (e.g. 1e-3) */
    /* state */
    double mean, var;
    uint32_t n;
    int in_alarm;
    uint32_t n_invalid; /* non-finite samples (NaN/Inf) rejected so far */
} sl_ewma;

typedef enum { SL_EV_NONE = 0, SL_EV_ALARM = 1, SL_EV_CLEAR = 2 } sl_ewma_event;

void sl_ewma_init(sl_ewma *d, double alpha, double z_on, double z_off, uint32_t warmup);

/* Feed one sample. Writes the z-score (computed against the state BEFORE this
 * sample) to *z_out if non-NULL. Returns an alarm transition event.
 * While in alarm, the baseline is frozen so the excursion does not poison it.
 *
 * Edge cases (tested in core/tests/test_core.c):
 * - Non-finite input (NaN, +/-Inf) is rejected: the state is left unchanged,
 *   *z_out is set to NAN, n_invalid is incremented and SL_EV_NONE is returned.
 *   It neither raises nor clears an alarm. The caller (watchdog) decides how to
 *   report a sensor fault; it can read n_invalid.
 * - The first sample seeds the mean and returns z = 0.
 * - Warmup: no transition is reported while fewer than `warmup` samples have
 *   been accepted before this one, so the first alarm can fire on the sample
 *   with index `warmup` (0-based, counting accepted samples only).
 * - Constant input: the variance is 0, the std dev is floored at min_std, and
 *   z is exactly 0, so a flat signal never alarms. A later step larger than
 *   z_on * min_std does alarm.
 * - A sustained level shift keeps the alarm on, because the baseline is frozen
 *   while in alarm. It clears only when the signal returns within z_off. */
sl_ewma_event sl_ewma_update(sl_ewma *d, double x, double *z_out);

#endif
