/* SentinelLog platform layer - QNX 8.0 implementation.
 * STATUS: DRAFT, not yet compiled with qcc. Verify in the first laptop window (docs/NEXT_WINDOW.md).
 * Each QNX call cites the QNX 8.0 doc page it relies on (Library Reference). */
#include "plat.h"
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>
#include <sys/neutrino.h>   /* ChannelCreate, ConnectAttach, MsgReceivePulse - Library Reference */
#include <sys/siginfo.h>    /* SIGEV_PULSE_INIT */
#include <sys/slog2.h>      /* slog2 - Library Reference: slog2f() */

#define PULSE_CODE_TICK (_PULSE_CODE_MINAVAIL + 1)

static int chid = -1, coid = -1;
static timer_t timer_id;
static uint64_t period, next_target;

static uint64_t ts_ns(const struct timespec *t) { return (uint64_t)t->tv_sec * 1000000000ULL + (uint64_t)t->tv_nsec; }

uint64_t plat_now_ns(void)  { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return ts_ns(&t); }
uint64_t plat_wall_ns(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t);  return ts_ns(&t); }

int plat_set_fifo(int prio) {
    /* Library Reference: pthread_setschedparam(); QNX priorities 1..255 for non-root need procmgr abilities. */
    struct sched_param sp;
    sp.sched_priority = prio;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) == 0 ? 0 : -1;
}

int plat_periodic_start(uint64_t period_ns) {
    /* Pattern from the QNX Getting Started guide "Clocks, Timers, and Getting a Kick Every So Often":
     * ChannelCreate + ConnectAttach + SIGEV_PULSE_INIT + timer_create + timer_settime. */
    struct sigevent ev;
    struct itimerspec its;
    period = period_ns;
    chid = ChannelCreate(0);
    if (chid == -1) return -1;
    coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) return -1;
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, PULSE_CODE_TICK, 0);
    if (timer_create(CLOCK_MONOTONIC, &ev, &timer_id) == -1) return -1;
    its.it_value.tv_sec = (time_t)(period_ns / 1000000000ULL);
    its.it_value.tv_nsec = (long)(period_ns % 1000000000ULL);
    its.it_interval = its.it_value;
    next_target = plat_now_ns() + period_ns;
    return timer_settime(timer_id, 0, &its, NULL) == -1 ? -1 : 0;
}

int plat_periodic_wait(void) {
    struct _pulse p;
    uint64_t now;
    int late = 0;
    for (;;) {
        if (MsgReceivePulse(chid, &p, sizeof p, NULL) == -1) return 0;
        if (p.code == PULSE_CODE_TICK) break;
    }
    now = plat_now_ns();
    if (now > next_target + period) late = (int)((now - next_target) / period);
    next_target += period;
    return late;
}

void plat_log(int level, const char *fmt, ...) {
    /* TODO(agent B): register a slog2 buffer set once (slog2_register) and use slog2f/slog2fa.
     * Until then, log to stderr so the first build compiles with minimal API surface. */
    static const char *lv[] = {"INFO", "WARN", "ERR"};
    va_list ap;
    fprintf(stderr, "[%s] ", lv[level < 0 || level > 2 ? 0 : level]);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}
