/* SentinelLog platform layer - Linux/POSIX DEVELOPMENT STAND-IN. Not the submission target. */
#define _POSIX_C_SOURCE 200809L
#include "plat.h"
#include <pthread.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <time.h>

static struct timespec next_tick;
static uint64_t period;

static uint64_t ts_ns(const struct timespec *t) { return (uint64_t)t->tv_sec * 1000000000ULL + (uint64_t)t->tv_nsec; }

uint64_t plat_now_ns(void)  { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return ts_ns(&t); }
uint64_t plat_wall_ns(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t);  return ts_ns(&t); }

int plat_set_fifo(int prio) {
    struct sched_param sp;
    sp.sched_priority = prio;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) == 0 ? 0 : -1;
}

int plat_periodic_start(uint64_t period_ns) {
    period = period_ns;
    clock_gettime(CLOCK_MONOTONIC, &next_tick);
    return 0;
}

int plat_periodic_wait(void) {
    uint64_t target, now;
    int late = 0;
    next_tick.tv_nsec += (long)period;
    while (next_tick.tv_nsec >= 1000000000L) { next_tick.tv_nsec -= 1000000000L; next_tick.tv_sec++; }
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_tick, NULL);
    target = ts_ns(&next_tick);
    now = plat_now_ns();
    if (now > target + period) late = (int)((now - target) / period);
    return late;
}

void plat_log(int level, const char *fmt, ...) {
    static const char *lv[] = {"INFO", "WARN", "ERR"};
    va_list ap;
    fprintf(stderr, "[%s] ", lv[level < 0 || level > 2 ? 0 : level]);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}
