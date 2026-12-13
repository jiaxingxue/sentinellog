/* SentinelLog - triage features + exported decision tree (docs/SPEC.md section 7). See triage_feat.h.
 * Deterministic: plain double arithmetic in a fixed order, no allocation, no -ffast-math. */
#include "triage_feat.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* m2cgen output (MIT): defines triage_score(double *input, double *output). */
#include "triage_model.h"

static const char *const NAMES[] = {"NOMINAL", "TRANSIENT", "DRIFT", "SENSOR_FAULT", "EXCURSION",
                                    "UNCLASSIFIED"};

const char *sl_triage_class_name(int cls) {
    return (cls >= 0 && cls <= SL_TC_UNCLASSIFIED) ? NAMES[cls] : NAMES[SL_TC_UNCLASSIFIED];
}

static double odev(float x, double mu, double sd, double s) {
    double v = (double)x;
    if (!isfinite(v)) return 0.0;
    return s * (v - mu) / sd;
}

static double mean_dev(const float *x, int a, int b, double mu, double sd, double s) {   /* [a, b) */
    double sum = 0.0;
    int i;
    for (i = a; i < b; i++) sum += odev(x[i], mu, sd, s);
    return sum / (double)(b - a);
}

void sl_triage_features(const sl_triage_req *r, double f[SL_TRIAGE_NFEAT]) {
    double mu = r->mu, sd = r->sd > 0.0 ? r->sd : 1e-3, s = r->z < 0.0 ? -1.0 : 1.0;
    double pre_early, pre_late, post_mean, ss = 0.0, d;
    int i, elev = 0;

    pre_early = mean_dev(r->pre, 0, 16, mu, sd, s);
    pre_late = mean_dev(r->pre, 16, SL_TRIAGE_PRE - 1, mu, sd, s);
    post_mean = mean_dev(r->post, 0, SL_TRIAGE_POST, mu, sd, s);
    for (i = 0; i < SL_TRIAGE_POST; i++) {
        d = odev(r->post[i], mu, sd, s);
        ss += (d - post_mean) * (d - post_mean);
        if (d > 3.0) elev++;
    }
    f[0] = fabs(r->z);
    f[1] = pre_late;
    f[2] = pre_late - pre_early;
    f[3] = post_mean;
    f[4] = mean_dev(r->post, 24, SL_TRIAGE_POST, mu, sd, s);
    f[5] = mean_dev(r->post, 16, SL_TRIAGE_POST, mu, sd, s) - mean_dev(r->post, 0, 16, mu, sd, s);
    f[6] = sqrt(ss / (double)SL_TRIAGE_POST);
    f[7] = (double)elev / (double)SL_TRIAGE_POST;
    if (!isfinite(f[0])) f[0] = 0.0;
}

int sl_triage_classify(const double f[SL_TRIAGE_NFEAT], double *conf) {
    double in[SL_TRIAGE_NFEAT], out[SL_TC_NMODEL];
    int i, best = 0;
    memcpy(in, f, sizeof in);
    memset(out, 0, sizeof out);
    triage_score(in, out);
    for (i = 1; i < SL_TC_NMODEL; i++)
        if (out[i] > out[best]) best = i;   /* ties: lowest class index, same as numpy argmax */
    if (conf) *conf = out[best];
    return best;
}

int sl_triage_format(char *buf, unsigned cap, uint32_t alarm_id, int cls, double conf,
                     unsigned long long triage_us) {
    if (triage_us > SL_TRIAGE_BUDGET_US || cls < 0 || cls >= SL_TC_NMODEL || !(conf >= 0.0 && conf <= 1.0)) {
        cls = SL_TC_UNCLASSIFIED;
        conf = 0.0;
    }
    return snprintf(buf, cap, "triage|TRIAGE|alarm_id=%u class=%s conf=%.2f model=%s triage_us=%llu%s\n",
                    (unsigned)alarm_id, sl_triage_class_name(cls), conf, SL_TRIAGE_MODEL_SHA12, triage_us,
                    conf < SL_TRIAGE_REVIEW_BELOW ? " review=human" : "");
}
