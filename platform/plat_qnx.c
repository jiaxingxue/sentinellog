/* SentinelLog platform layer - QNX 8.0 implementation.
 * STATUS: DRAFT, not yet compiled with qcc (needs-laptop). Verify in the first laptop window (docs/NEXT_WINDOW.md).
 * Each QNX call cites the QNX 8.0 doc page it relies on (Library Reference). */
#include "plat.h"
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/neutrino.h>   /* ChannelCreate, ConnectAttach, MsgReceivePulse - Library Reference */
#include <sys/siginfo.h>    /* SIGEV_PULSE_INIT */
#include <sys/slog2.h>      /* slog2_register(), slog2c() - Library Reference, link with -l slog2 */
#include <sys/iofunc.h>     /* name_attach() synopsis includes sys/iofunc.h + sys/dispatch.h */
#include <sys/dispatch.h>   /* name_attach, name_detach, name_open, name_close */
#include <sys/iomsg.h>      /* _IO_CONNECT, _IO_MAX */

#define QNX_DOC "https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/"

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
    /* _NTO_CHF_FIXED_PRIORITY: the sampler keeps its own priority (SPEC section 1) whatever the
     * pulse priority. QNX 8.0 Library Reference: ChannelCreate()
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/c/channelcreate.html */
    chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY);
    if (chid == -1) return -1;
    coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) return -1;
    /* Deliver the tick pulse at the CALLING thread's current priority (call this after
     * plat_set_fifo()). The receiving thread runs at the pulse's priority (System Architecture:
     * "Priority inheritance and messages"). SIGEV_PULSE_PRIO_INHERIT would make it the process's
     * launch priority instead (10 from a shell), which is what Window 3's pidin showed for
     * sensor_sim ("10f"). The explicit priority follows the QNX 8.0 timer_create() example.
     * QNX 8.0 Library Reference: timer_create()
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/t/timer_create.html
     * System Architecture: Priority inheritance and messages
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.sys_arch/topic/ipc_Priority_inheritance_messages.html */
    {
        struct sched_param sp;
        int pol, prio = 10;
        if (pthread_getschedparam(pthread_self(), &pol, &sp) == 0) prio = sp.sched_priority;
        SIGEV_PULSE_INIT(&ev, coid, prio, PULSE_CODE_TICK, 0);
    }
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

/* ---- Logging: slog2 (view on target with `slog2info`), mirrored to stderr for run.log ----
 * QNX 8.0 Library Reference: slog2_register()  QNX_DOC "s/slog2_register.html"
 *                            slog2c()          QNX_DOC "s/slog2c.html"
 * The buffer set is named after the program (__progname), as in the slog2_register() example. */
extern char *__progname;
static slog2_buffer_t slog_buf;
static int slog_state = 0;   /* 0 = not tried, 1 = registered, -1 = failed (stderr only) */

static void slog_init(void) {
    slog2_buffer_set_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.buffer_set_name = __progname;
    cfg.num_buffers = 1;
    cfg.verbosity_level = SLOG2_INFO;
    cfg.buffer_config[0].buffer_name = "sentinellog";
    cfg.buffer_config[0].num_pages = 4;
    cfg.max_retries = (uint32_t)-1;
    slog_state = slog2_register(&cfg, &slog_buf, 0) == -1 ? -1 : 1;
}

void plat_log(int level, const char *fmt, ...) {
    static const char *lv[] = {"INFO", "WARN", "ERR"};
    static const uint8_t sev[] = {SLOG2_INFO, SLOG2_WARNING, SLOG2_ERROR};
    char text[512];
    va_list ap;
    if (level < 0 || level > 2) level = 0;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    if (slog_state == 0) slog_init();   /* first call; plat_log is not called from the alarm path */
    if (slog_state == 1) slog2c(slog_buf, 0, sev[level], text);
    fprintf(stderr, "[%s] %s\n", lv[level], text);
}

/* ---- Message channels: name_attach()/name_open() + MsgSend()/MsgReceive()/MsgReply() ----
 * QNX 8.0 Library Reference: name_attach()  QNX_DOC "n/name_attach.html"
 *                            name_detach()  QNX_DOC "n/name_detach.html"
 *                            name_open()    QNX_DOC "n/name_open.html"
 *                            name_close()   QNX_DOC "n/name_close.html"
 *                            MsgSendv()     QNX_DOC "m/msgsendv.html"
 *                            MsgReceivev()  QNX_DOC "m/msgreceivev.html"
 *                            MsgReply()     QNX_DOC "m/msgreply.html"
 *                            MsgError()     QNX_DOC "m/msgerror.html"
 *                            ConnectDetach() QNX_DOC "c/connectdetach.html"
 * Every message starts with a uint16_t type outside the reserved system range 0.._IO_MAX, as the
 * name_attach() page's Caveats ask. The server answers each message at once with MsgReply(EOK),
 * so plat_send() returns as soon as the server has the bytes (plat.h contract). */
#define SL_CHAN_MSG_TYPE ((uint16_t)(_IO_MAX + 0x53))

/* Wire header. It is a union with struct _pulse so that a pulse delivered into it by
 * MsgReceivev() fits whole (scoid sits past the first 8 bytes). Both ends send and receive
 * sizeof(chan_hdr) bytes of header, so the payload offset matches. */
typedef union {
    struct { uint16_t type; uint16_t reserved; uint32_t len; } m;
    struct _pulse pulse;
} chan_hdr;

struct plat_chan {
    name_attach_t *att;   /* server end */
    int coid;             /* client end */
};

static int chan_name_ok(const char *name) {
    size_t i, n = name ? strlen(name) : 0;
    if (n < 1 || n > 31) return 0;
    for (i = 0; i < n; i++) {
        char c = name[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '.' || c == '-')) return 0;
    }
    return 1;
}

plat_chan *plat_chan_server(const char *name) {
    plat_chan *c;
    if (!chan_name_ok(name)) { errno = EINVAL; return NULL; }
    if ((c = calloc(1, sizeof *c)) == NULL) return NULL;
    c->coid = -1;
    /* The server thread keeps its own SPEC section 1 priority (watchdog: 30) instead of taking on
     * each sender's priority (sensor_sim: 40) or a pulse's: a channel created with
     * _NTO_CHF_FIXED_PRIORITY (plus the flags name_attach(NULL, ...) itself uses: _NTO_CHF_DISCONNECT,
     * _NTO_CHF_UNBLOCK, _NTO_CHF_COID_DISCONNECT; plat_recv skips their pulses),
     * wrapped in a dispatch handle, then passed to name_attach(). If that fails, fall back to
     * name_attach(NULL, ...), which creates its own channel (priority then follows senders).
     * QNX 8.0 Library Reference: ChannelCreate(), dispatch_create_channel(), name_attach()
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/c/channelcreate.html
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/d/dispatch_create_channel.html
     *   https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/n/name_attach.html */
    {
        int fchid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT | _NTO_CHF_UNBLOCK | _NTO_CHF_COID_DISCONNECT);
        dispatch_t *dpp = fchid == -1 ? NULL : dispatch_create_channel(fchid, 0);
        if (dpp) c->att = name_attach(dpp, name, 0);
        if (!c->att) {
            if (dpp) dispatch_destroy(dpp);   /* Library Reference: dispatch_destroy() d/dispatch_destroy.html */
            else if (fchid != -1) ChannelDestroy(fchid);
            plat_log(PLAT_WARN, "plat_chan_server: fixed-priority channel failed; priority will follow senders");
            c->att = name_attach(NULL, name, 0);
        }
    }
    if (c->att == NULL) { int e = errno; free(c); errno = e; return NULL; }
    return c;
}

plat_chan *plat_chan_connect(const char *name) {
    plat_chan *c;
    if (!chan_name_ok(name)) { errno = EINVAL; return NULL; }
    if ((c = calloc(1, sizeof *c)) == NULL) return NULL;
    c->coid = name_open(name, 0);
    if (c->coid == -1) { int e = errno; free(c); errno = e; return NULL; }
    return c;
}

int plat_send(plat_chan *c, const void *buf, size_t len) {
    chan_hdr h;
    iov_t siov[2];
    if (!c || c->coid == -1) { errno = EINVAL; return -1; }
    if (len > PLAT_CHAN_MAX) { errno = EMSGSIZE; return -1; }
    memset(&h, 0, sizeof h);
    h.m.type = SL_CHAN_MSG_TYPE;
    h.m.len = (uint32_t)len;
    SETIOV(&siov[0], &h, sizeof h);
    SETIOV(&siov[1], (void *)buf, len);   /* SETIOV takes void *; MsgSendv only reads it */
    /* Blocks until the server's MsgReply(); no reply data. Retries on EINTR. */
    for (;;) {
        if (MsgSendv(c->coid, siov, 2, NULL, 0) != -1) return 0;
        if (errno != EINTR) return -1;
    }
}

int plat_recv(plat_chan *c, void *buf, size_t cap) {
    chan_hdr h;
    iov_t riov[2];
    struct _msg_info info;
    rcvid_t rcvid;
    if (!c || !c->att) { errno = EINVAL; return -1; }
    for (;;) {
        SETIOV(&riov[0], &h, sizeof h);
        SETIOV(&riov[1], buf, cap);
        rcvid = MsgReceivev(c->att->chid, riov, 2, &info);
        if (rcvid == -1) { if (errno == EINTR) continue; return -1; }
        if (rcvid == 0) {   /* a pulse, received whole into the union */
            /* name_attach() page: a client that goes away leaves a disconnect pulse; detach its scoid. */
            if (h.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(h.pulse.scoid);
            continue;
        }
        if (info.msglen < sizeof h.m) { MsgError(rcvid, EINVAL); continue; }
        if (h.m.type == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }   /* from name_open() */
        if (h.m.type != SL_CHAN_MSG_TYPE) { MsgError(rcvid, ENOSYS); continue; }    /* incl. 0.._IO_MAX */
        if (h.m.len > cap || info.srcmsglen > sizeof h + cap) {
            MsgError(rcvid, EMSGSIZE);   /* plat.h: oversize message is discarded */
            errno = EMSGSIZE;
            return -1;
        }
        if (info.msglen != sizeof h + h.m.len) { MsgError(rcvid, EINVAL); continue; }   /* length lies */
        MsgReply(rcvid, EOK, NULL, 0);   /* reply at once: sender unblocks before we process */
        return (int)h.m.len;
    }
}

void plat_chan_close(plat_chan *c) {
    if (!c) return;
    if (c->att) name_detach(c->att, 0);
    if (c->coid != -1) name_close(c->coid);
    free(c);
}
