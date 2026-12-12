/* SentinelLog - sample message sent from sensor_sim to watchdog over plat_chan (docs/SPEC.md s.1, s.4).
 * Both ends are built from the same tree for the same target, so a fixed native-endian struct is fine. */
#ifndef SL_MSG_H
#define SL_MSG_H
#include <stdint.h>

#define SL_CHAN_WATCHDOG  "watchdog"     /* plat_chan name the watchdog attaches */
#define SL_SAMPLE_MAGIC   0x534C3031u    /* "SL01" */

enum {
    SL_SAMPLE_F_FAULT = 1u,  /* ground truth: sensor_sim injected a fault into this sample */
    SL_SAMPLE_F_END   = 2u   /* last message of a run: watchdog flushes and exits */
};

typedef struct {
    uint32_t magic;   /* SL_SAMPLE_MAGIC */
    uint32_t flags;   /* SL_SAMPLE_F_* */
    uint64_t seq;     /* sample number, from 1 */
    uint64_t t_ns;    /* plat_now_ns() (CLOCK_MONOTONIC) when the sample was taken */
    double   value;   /* sensor reading */
    uint32_t late;    /* periods the sampler woke late before this sample (0 = on time) */
    uint32_t reserved;
} sl_sample_msg;

#endif
