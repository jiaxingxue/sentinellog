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

/* ---- Message channels: UNIX datagram sockets (dev stand-in for name_attach/MsgSend) ---- */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <unistd.h>

struct plat_chan {
    int fd;
    int is_server;
    struct sockaddr_un addr;
};

static int chan_addr(const char *name, struct sockaddr_un *a) {
    size_t i, n = name ? strlen(name) : 0;
    if (n < 1 || n > 31) { errno = EINVAL; return -1; }
    for (i = 0; i < n; i++) {
        char ch = name[i];
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
              ch == '_' || ch == '.' || ch == '-')) { errno = EINVAL; return -1; }
    }
    memset(a, 0, sizeof *a);
    a->sun_family = AF_UNIX;
    snprintf(a->sun_path, sizeof a->sun_path, "/tmp/sentinellog-%s", name);
    return 0;
}

static plat_chan *chan_open(const char *name, int server) {
    plat_chan *c = calloc(1, sizeof *c);
    int e;
    if (!c) return NULL;
    if (chan_addr(name, &c->addr) == -1) { free(c); return NULL; }
    c->is_server = server;
    c->fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (c->fd == -1) goto fail;
    if (server) {
        unlink(c->addr.sun_path);  /* stale socket from a crashed run */
        if (bind(c->fd, (struct sockaddr *)&c->addr, sizeof c->addr) == -1) goto fail;
    } else {
        if (connect(c->fd, (struct sockaddr *)&c->addr, sizeof c->addr) == -1) goto fail;
    }
    return c;
fail:
    e = errno;
    if (c->fd != -1) close(c->fd);
    free(c);
    errno = e;
    return NULL;
}

plat_chan *plat_chan_server(const char *name)  { return chan_open(name, 1); }
plat_chan *plat_chan_connect(const char *name) { return chan_open(name, 0); }

int plat_send(plat_chan *c, const void *buf, size_t len) {
    ssize_t n;
    if (!c || c->is_server) { errno = EINVAL; return -1; }
    if (len > PLAT_CHAN_MAX) { errno = EMSGSIZE; return -1; }
    do { n = send(c->fd, buf, len, 0); } while (n == -1 && errno == EINTR);
    return n == (ssize_t)len ? 0 : -1;
}

int plat_recv(plat_chan *c, void *buf, size_t cap) {
    struct iovec iov;
    struct msghdr mh;
    ssize_t n;
    if (!c || !c->is_server) { errno = EINVAL; return -1; }
    for (;;) {
        memset(&mh, 0, sizeof mh);
        iov.iov_base = buf;
        iov.iov_len = cap;
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        n = recvmsg(c->fd, &mh, 0);
        if (n == -1 && errno == EINTR) continue;
        if (n == -1) return -1;
        if (mh.msg_flags & MSG_TRUNC) { errno = EMSGSIZE; return -1; }
        return (int)n;
    }
}

void plat_chan_close(plat_chan *c) {
    if (!c) return;
    close(c->fd);
    if (c->is_server) unlink(c->addr.sun_path);
    free(c);
}
