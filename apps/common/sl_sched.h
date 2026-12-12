/* SentinelLog - log the calling thread's actual scheduling policy and priority, so a run shows
 * what the OS granted, not just what was requested (SPEC section 1 priorities).
 * POSIX pthread_getschedparam(). QNX 8.0 Library Reference: pthread_getschedparam()
 * https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/p/pthread_getschedparam.html
 * Note for QNX: a thread that receives messages inherits each sender's priority by default, so a
 * later pidin may show a server (e.g. watchdog, receiving from sensor_sim at 40) above its own base. */
#ifndef SL_SCHED_H
#define SL_SCHED_H
#include <pthread.h>
#include <sched.h>
#include "../../platform/plat.h"

static inline void sl_log_sched(const char *who) {
    int pol;
    struct sched_param sp;
    if (pthread_getschedparam(pthread_self(), &pol, &sp) != 0) {
        plat_log(PLAT_WARN, "%s: pthread_getschedparam failed", who);
        return;
    }
    plat_log(PLAT_INFO, "%s: sched=%s prio=%d", who,
             pol == SCHED_FIFO ? "FIFO" : pol == SCHED_RR ? "RR" : "OTHER", sp.sched_priority);
}
#endif
