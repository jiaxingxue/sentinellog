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
} sl_ewma;

typedef enum { SL_EV_NONE = 0, SL_EV_ALARM = 1, SL_EV_CLEAR = 2 } sl_ewma_event;

void sl_ewma_init(sl_ewma *d, double alpha, double z_on, double z_off, uint32_t warmup);

/* Feed one sample. Writes the z-score (computed against the state BEFORE this
 * sample) to *z_out if non-NULL. Returns an alarm transition event.
 * While in alarm, the baseline is frozen so the excursion does not poison it. */
sl_ewma_event sl_ewma_update(sl_ewma *d, double x, double *z_out);

#endif
