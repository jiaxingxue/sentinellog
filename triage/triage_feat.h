/* SentinelLog - optional advisory triage (docs/SPEC.md section 7). Portable C99, no allocation.
 *
 * The watchdog hands triage one sl_triage_req per alarm, AFTER the alarm has been raised and
 * PRE+POST samples later. Triage turns it into scale-free features (deviations in units of the
 * detector's baseline standard deviation) and runs the decision tree in triage_model.h.
 *
 * The label is an advisory hint for human review. It is not a diagnosis, and nothing here can
 * suppress, delay or change an alarm: the alarm is already in the audit log when triage runs.
 *
 * triage/features.py is a line-by-line Python port of sl_triage_features(); keep them in step
 * (the golden test in triage/tests/test_triage.c checks both agree on triage/golden.csv). */
#ifndef SL_TRIAGE_FEAT_H
#define SL_TRIAGE_FEAT_H
#include <stdint.h>

#define SL_CHAN_TRIAGE      "triage"    /* plat_chan name the triage process attaches */
#define SL_TRIAGE_MAGIC     0x534C5431u /* "SLT1" */
#define SL_TRIAGE_PRE       32          /* samples up to and including the alarm sample */
#define SL_TRIAGE_POST      32          /* samples after the alarm sample (0.32 s at 100 Hz) */
#define SL_TRIAGE_NFEAT     8
#define SL_TRIAGE_BUDGET_US 5000        /* SPEC 7.2: over 5 ms per alarm -> UNCLASSIFIED */
#define SL_TRIAGE_REVIEW_BELOW 0.60     /* SPEC 7.2: conf below this adds review=human */

/* One request per alarm, watchdog -> triage. alarm_id == 0 means "end of run, exit". 296 bytes,
 * below PLAT_CHAN_MAX (512). Both ends come from the same tree and target: native layout. */
typedef struct {
    uint32_t magic;               /* SL_TRIAGE_MAGIC */
    uint32_t alarm_id;            /* same id as the ALARM record; 0 = end of run */
    double   mu, sd;              /* detector baseline when the alarm fired (sd floored, > 0) */
    double   z;                   /* z-score of the alarm sample */
    float    pre[SL_TRIAGE_PRE];  /* pre[SL_TRIAGE_PRE-1] is the alarm sample */
    float    post[SL_TRIAGE_POST];
} sl_triage_req;

/* Model classes (order = triage_model.h output order), then UNCLASSIFIED (never a model output). */
enum { SL_TC_NOMINAL = 0, SL_TC_TRANSIENT, SL_TC_DRIFT, SL_TC_SENSOR_FAULT, SL_TC_EXCURSION,
       SL_TC_NMODEL, SL_TC_UNCLASSIFIED = SL_TC_NMODEL };

const char *sl_triage_class_name(int cls);

/* Features, in this order (also the column order of data/scenarios.csv):
 *  0 z_abs        |z| of the alarm sample
 *  1 pre_level    mean oriented deviation of pre[16..30] (before the alarm sample)
 *  2 pre_slope    pre_level minus mean oriented deviation of pre[0..15]
 *  3 post_level   mean oriented deviation of post[0..31]
 *  4 post_tail    mean oriented deviation of post[24..31]
 *  5 post_slope   mean of post[16..31] minus mean of post[0..15] (oriented deviations)
 *  6 post_sd      standard deviation of post / sd
 *  7 post_elev    fraction of post samples with oriented deviation > 3
 * "Oriented deviation" = sign(z) * (x - mu) / sd, so an upward and a downward event look alike.
 * Non-finite samples count as deviation 0 (the watchdog already reports them as invalid=). */
void sl_triage_features(const sl_triage_req *r, double f[SL_TRIAGE_NFEAT]);

/* Runs the exported tree. Returns the class (0..SL_TC_NMODEL-1); *conf = its leaf probability. */
int sl_triage_classify(const double f[SL_TRIAGE_NFEAT], double *conf);

/* Formats the audit event (SPEC 7.2), "triage|TRIAGE|alarm_id=<n> class=<C> conf=<x.xx> model=<sha12>
 * triage_us=<n>[ review=human]\n". If triage_us is over SL_TRIAGE_BUDGET_US the class becomes
 * UNCLASSIFIED with conf=0.00. A conf below SL_TRIAGE_REVIEW_BELOW adds review=human.
 * Returns the length written (as snprintf), the line is always terminated. */
int sl_triage_format(char *buf, unsigned cap, uint32_t alarm_id, int cls, double conf,
                     unsigned long long triage_us);

/* First 12 hex chars of SHA-256(triage/triage_model.h), set by the build (-DSL_TRIAGE_MODEL_SHA12). */
#ifndef SL_TRIAGE_MODEL_SHA12
#define SL_TRIAGE_MODEL_SHA12 "unknown"
#endif

#endif
