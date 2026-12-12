/* watchdog - SentinelLog real-time EWMA/z-score anomaly watchdog (docs/SPEC.md sections 1-3, 5).
 *
 * Receives samples from sensor_sim over plat_chan, runs core/ewma.c on each one and raises the
 * alarm in the same period. Events go to the audit log (/dev/auditlog on QNX) as one
 * "<src>|<type>|<msg>\n" write per event (SPEC section 3).
 *
 * The alarm path must not depend on auditlogd (SPEC section 1). So the receive loop never does
 * I/O itself: it only copies event text into fixed in-memory queues. Two lower-priority writer
 * threads drain them: one owns the audit device, the other stdout and the metrics file, so a hung
 * (not just dead) auditlogd can only back up audit events, never the visible alarm:
 *   - the audit device is opened with O_NONBLOCK, and a failed open or write is a dropped event;
 *   - if the queue is full, the alarm path drops the event and counts it (never waits);
 *   - once the audit device accepts writes again, the writer first records
 *     "watchdog|AUDIT_GAP|dropped=<n> reason=<...>" so the gap is itself in the chain.
 *
 * metrics.csv (-m, SPEC sections 5-6), "ts_ns,metric,value", ts_ns = CLOCK_REALTIME like audit.log:
 *   alarm_latency_us  one row per alarm: sample timestamp -> alarm raised, in microseconds;
 *   deadline_miss     one row per summary window (every -S samples, 1 s at 100 Hz): the number of
 *                     samples in that window whose sampler woke more than one period late.
 *
 * Optional advisory triage (SPEC section 7, build with TRIAGE=1, run with -T): after an alarm has
 * been raised and queued, the receive loop copies the last SL_TRIAGE_PRE samples and the next
 * SL_TRIAGE_POST samples into a request (memory copies only). A separate thread at SCHED_FIFO 10
 * sends it to the triage process. Nothing on the alarm path waits for triage; a full queue or a
 * missing triage process only drops the request (counted). TRIAGE=0 compiles none of this.
 *
 * Usage: watchdog [-a audit_path] [-m metrics.csv] [-c channel] [-A alpha] [-z z_on] [-Z z_off]
 *                 [-w warmup] [-S summary_every] [-P prio] [-W writer_prio] [-b] [-T]
 *   -b  test hook: open the audit device without O_NONBLOCK (simulates a hung auditlogd on a FIFO)
 *   -T  send alarms to the triage process (only in a TRIAGE=1 build)
 */
#include "../../core/ewma.h"
#include "../../platform/plat.h"
#include "../common/sl_msg.h"
#include "../common/sl_sched.h"
#ifdef SL_TRIAGE
#include "../../triage/triage_feat.h"
#endif
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define WATCHDOG_PRIO 30   /* SPEC section 1: SCHED_FIFO 30 */
#define WRITER_PRIO   20   /* below the alarm path; same as auditlogd */
#define Q_LEN         256
#define Q_TEXT        520  /* one audit event is at most 512 bytes (SPEC section 3) */
#define RETRY_NS      200000000ULL  /* reopen the audit device at most every 200 ms */

enum { Q_AUDIT = 0, Q_METRIC = 1, Q_CONSOLE = 2 };

typedef struct { int kind; char text[Q_TEXT]; } q_item;

/* A fixed queue drained by one writer thread. Two of them: QA feeds the audit device only, QO feeds
 * the console and metrics.csv, so a hung auditlogd can back up audit events but never the visible
 * alarm. Each mutex is held only for a bounded copy. */
typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    q_item items[Q_LEN];
    unsigned head, count;
    int stop, done;
    unsigned long long dropped;   /* queue-full drops, guarded by mu */
} wq;

static wq QA, QO;

static const char *audit_path = "/dev/auditlog";
static const char *metrics_path = NULL;
static int writer_prio = WRITER_PRIO;
static int audit_blocking = 0;   /* -b test hook: open without O_NONBLOCK to simulate a hung auditlogd */

static void wq_init(wq *q) {
    memset(q, 0, sizeof *q);
    pthread_mutex_init(&q->mu, NULL);
    pthread_cond_init(&q->cv, NULL);
}

/* ---- alarm path side: never blocks on I/O ---- */

static void q_push(int kind, const char *fmt, ...) {
    wq *q = kind == Q_AUDIT ? &QA : &QO;
    va_list ap;
    q_item *it;
    pthread_mutex_lock(&q->mu);
    if (q->count == Q_LEN) {   /* full: drop and count, never wait */
        q->dropped++;
        pthread_mutex_unlock(&q->mu);
        return;
    }
    it = &q->items[(q->head + q->count) % Q_LEN];
    it->kind = kind;
    va_start(ap, fmt);
    vsnprintf(it->text, sizeof it->text, fmt, ap);
    va_end(ap);
    q->count++;
    pthread_cond_signal(&q->cv);
    pthread_mutex_unlock(&q->mu);
}

/* Writer side: take the next item; returns 0 once the queue is stopped and empty. */
static int q_pop(wq *q, q_item *out) {
    pthread_mutex_lock(&q->mu);
    while (q->count == 0 && !q->stop) pthread_cond_wait(&q->cv, &q->mu);
    if (q->count == 0) { pthread_mutex_unlock(&q->mu); return 0; }
    *out = q->items[q->head];
    q->head = (q->head + 1) % Q_LEN;
    q->count--;
    pthread_mutex_unlock(&q->mu);
    return 1;
}

static void q_stop(wq *q) {
    pthread_mutex_lock(&q->mu);
    q->stop = 1;
    pthread_cond_broadcast(&q->cv);
    pthread_mutex_unlock(&q->mu);
}

static void q_mark_done(wq *q) {
    pthread_mutex_lock(&q->mu);
    q->done = 1;
    pthread_cond_broadcast(&q->cv);
    pthread_mutex_unlock(&q->mu);
}

/* ---- writer thread: all I/O happens here ---- */

static int audit_fd = -1;
static uint64_t next_retry_ns = 0;
static unsigned long long gap_unavail = 0;     /* drops since the last AUDIT_GAP record */
static unsigned long long gap_qfull_seen = 0;  /* QA.dropped already reported */
static unsigned long long audit_written = 0, audit_dropped_total = 0;
static FILE *metrics = NULL;

/* One write() = one event (SPEC section 3). Returns 0 if the event reached the device. */
static int audit_write_raw(const char *line) {
    size_t len = strlen(line);
    ssize_t n;
    if (audit_fd == -1) {
        uint64_t now = plat_now_ns();
        if (now < next_retry_ns) return -1;
        /* POSIX open() with O_NONBLOCK. The design does not rely on it: on QNX a write() to a
         * resource manager is a message to auditlogd, so all audit I/O stays on this thread.
         * QNX 8.0 Library Reference: open()
         * https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/o/open.html */
        audit_fd = open(audit_path, audit_blocking ? O_WRONLY : (O_WRONLY | O_NONBLOCK));
        if (audit_fd == -1) { next_retry_ns = now + RETRY_NS; return -1; }
    }
    n = write(audit_fd, line, len);
    if (n == (ssize_t)len) return 0;
    if (n == -1 && errno == EAGAIN) return -1;   /* device busy: drop, keep the fd */
    close(audit_fd);                              /* device gone (EPIPE, EBADF, ...): reopen later */
    audit_fd = -1;
    next_retry_ns = plat_now_ns() + RETRY_NS;
    return -1;
}

static void audit_write(const char *line) {
    unsigned long long qfull;
    pthread_mutex_lock(&QA.mu);
    qfull = QA.dropped;
    pthread_mutex_unlock(&QA.mu);

    if (gap_unavail || qfull != gap_qfull_seen) {
        char gap[128];
        unsigned long long newq = qfull - gap_qfull_seen;
        if (gap_unavail && newq)
            snprintf(gap, sizeof gap, "watchdog|AUDIT_GAP|dropped=%llu reason=auditlogd_unavailable+queue_full\n",
                     gap_unavail + newq);
        else
            snprintf(gap, sizeof gap, "watchdog|AUDIT_GAP|dropped=%llu reason=%s\n", gap_unavail + newq,
                     gap_unavail ? "auditlogd_unavailable" : "queue_full");
        if (audit_write_raw(gap) != 0) { gap_unavail++; audit_dropped_total++; return; }
        audit_written++;
        gap_unavail = 0;
        gap_qfull_seen = qfull;
    }
    if (audit_write_raw(line) == 0) audit_written++;
    else { gap_unavail++; audit_dropped_total++; }
}

static void *audit_main(void *arg) {   /* the only thread that touches the audit device */
    q_item it;
    (void)arg;
    if (plat_set_fifo(writer_prio) != 0)
        plat_log(PLAT_WARN, "watchdog: audit writer SCHED_FIFO %d not permitted", writer_prio);
    sl_log_sched("watchdog audit writer");
    while (q_pop(&QA, &it)) audit_write(it.text);
    q_mark_done(&QA);
    return NULL;
}

static void *other_main(void *arg) {   /* console alarm lines and metrics.csv */
    q_item it;
    (void)arg;
    if (plat_set_fifo(writer_prio) != 0)
        plat_log(PLAT_WARN, "watchdog: console writer SCHED_FIFO %d not permitted", writer_prio);
    sl_log_sched("watchdog console writer");
    while (q_pop(&QO, &it)) {
        if (it.kind == Q_METRIC) { if (metrics) { fputs(it.text, metrics); fflush(metrics); } }
        else { fputs(it.text, stdout); fflush(stdout); }
    }
    q_mark_done(&QO);
    return NULL;
}

#ifdef SL_TRIAGE
/* ---- optional triage forwarder (SPEC section 7): off the alarm path ---- */

#define TRIAGE_FWD_PRIO 10   /* SPEC section 1: triage runs at SCHED_FIFO 10, below everything else */
#define TQ_LEN          8

static struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    sl_triage_req items[TQ_LEN];
    unsigned head, count;
    int stop, done;
    unsigned long long dropped, sent, failed;
} TQ;

static void tq_push(const sl_triage_req *r) {   /* alarm path side: bounded copy, never waits */
    pthread_mutex_lock(&TQ.mu);
    if (TQ.count == TQ_LEN) TQ.dropped++;
    else {
        TQ.items[(TQ.head + TQ.count) % TQ_LEN] = *r;
        TQ.count++;
        pthread_cond_signal(&TQ.cv);
    }
    pthread_mutex_unlock(&TQ.mu);
}

static void *triage_main(void *arg) {
    plat_chan *tc = NULL;
    sl_triage_req r;
    (void)arg;
    if (plat_set_fifo(TRIAGE_FWD_PRIO) != 0)
        plat_log(PLAT_WARN, "watchdog: triage forwarder SCHED_FIFO %d not permitted", TRIAGE_FWD_PRIO);
    sl_log_sched("watchdog triage forwarder");
    for (;;) {
        int ok;
        pthread_mutex_lock(&TQ.mu);
        while (TQ.count == 0 && !TQ.stop) pthread_cond_wait(&TQ.cv, &TQ.mu);
        if (TQ.count == 0) { pthread_mutex_unlock(&TQ.mu); break; }
        r = TQ.items[TQ.head];
        TQ.head = (TQ.head + 1) % TQ_LEN;
        TQ.count--;
        pthread_mutex_unlock(&TQ.mu);
        /* Connect lazily: the triage process is optional and may start after us. On QNX the
         * triage server replies as soon as it has the message (plat.h), so this send is short. */
        if (!tc) tc = plat_chan_connect(SL_CHAN_TRIAGE);
        ok = tc && plat_send(tc, &r, sizeof r) == 0;
        if (!ok && tc) { plat_chan_close(tc); tc = plat_chan_connect(SL_CHAN_TRIAGE); ok = tc && plat_send(tc, &r, sizeof r) == 0; }
        pthread_mutex_lock(&TQ.mu);
        if (ok) TQ.sent++; else TQ.failed++;
        pthread_mutex_unlock(&TQ.mu);
    }
    /* End of run: tell the triage process (alarm_id 0), best effort. */
    if (!tc) tc = plat_chan_connect(SL_CHAN_TRIAGE);
    if (tc) {
        memset(&r, 0, sizeof r);
        r.magic = SL_TRIAGE_MAGIC;
        plat_send(tc, &r, sizeof r);
        plat_chan_close(tc);
    }
    pthread_mutex_lock(&TQ.mu);
    TQ.done = 1;
    pthread_cond_broadcast(&TQ.cv);
    pthread_mutex_unlock(&TQ.mu);
    return NULL;
}
#endif

/* ---- main: receive loop = alarm path ---- */

static void usage(void) {
    fprintf(stderr, "usage: watchdog [-a audit_path] [-m metrics.csv] [-c channel] [-A alpha] [-z z_on]\n"
                    "                [-Z z_off] [-w warmup] [-S summary_every] [-P prio] [-W writer_prio] [-b] [-T]\n");
}

int main(int argc, char **argv) {
    const char *chan_name = SL_CHAN_WATCHDOG;
    double alpha = 0.05, z_on = 4.0, z_off = 2.0;
    unsigned warmup = 50, summary_every = 100;
    int prio = WATCHDOG_PRIO, opt, n;
    plat_chan *ch;
    pthread_t audit_thr, other_thr;
    struct timespec deadline;
    int audit_done;
    sl_ewma det;
    sl_sample_msg m;
    /* per-summary window */
    unsigned win_n = 0, win_miss = 0, invalid_seen = 0;
    double win_sum = 0.0, win_maxz = 0.0;
    unsigned win_valid = 0;   /* samples in the window that the detector accepted (finite) */
    /* run totals */
    unsigned long long samples = 0, alarms = 0, misses = 0, bad_msgs = 0, lost = 0, last_seq = 0;
    unsigned alarm_id = 0;
    int triage_on = 0;
#ifdef SL_TRIAGE
    pthread_t triage_thr;
    float tr_ring[SL_TRIAGE_PRE];
    unsigned tr_pos = 0, tr_fill = 0, tr_post = 0, k;
    int tr_collecting = 0;
    unsigned long long tr_busy = 0;
    sl_triage_req tr_req;
#endif

    while ((opt = getopt(argc, argv, "a:bm:c:A:z:Z:w:S:P:W:Th")) != -1) {
        switch (opt) {
        case 'a': audit_path = optarg; break;
        case 'b': audit_blocking = 1; break;
        case 'm': metrics_path = optarg; break;
        case 'c': chan_name = optarg; break;
        case 'A': alpha = strtod(optarg, NULL); break;
        case 'z': z_on = strtod(optarg, NULL); break;
        case 'Z': z_off = strtod(optarg, NULL); break;
        case 'w': warmup = (unsigned)strtoul(optarg, NULL, 10); break;
        case 'S': summary_every = (unsigned)strtoul(optarg, NULL, 10); break;
        case 'P': prio = atoi(optarg); break;
        case 'W': writer_prio = atoi(optarg); break;
        case 'T': triage_on = 1; break;
        default: usage(); return 2;
        }
    }
    if (!(alpha > 0.0 && alpha <= 1.0) || summary_every == 0) { usage(); return 2; }
#ifndef SL_TRIAGE
    if (triage_on) { plat_log(PLAT_ERR, "watchdog: -T needs a TRIAGE=1 build (SPEC section 7.4)"); return 2; }
#endif

    /* A dying reader (auditlogd, or the dev FIFO) must not kill the watchdog with SIGPIPE. */
    signal(SIGPIPE, SIG_IGN);

    if (metrics_path && (metrics = fopen(metrics_path, "w")) == NULL) {
        plat_log(PLAT_ERR, "watchdog: cannot open %s: %s", metrics_path, strerror(errno));
        return 1;
    }
    if (metrics) fputs("ts_ns,metric,value\n", metrics);   /* SPEC section 6 */

    if ((ch = plat_chan_server(chan_name)) == NULL) {
        plat_log(PLAT_ERR, "watchdog: cannot attach channel '%s': %s", chan_name, strerror(errno));
        return 1;
    }
    wq_init(&QA);
    wq_init(&QO);
    if (pthread_create(&audit_thr, NULL, audit_main, NULL) != 0 ||
        pthread_create(&other_thr, NULL, other_main, NULL) != 0) {
        plat_log(PLAT_ERR, "watchdog: cannot start writer threads");
        return 1;
    }
#ifdef SL_TRIAGE
    memset(&TQ, 0, sizeof TQ);
    pthread_mutex_init(&TQ.mu, NULL);
    pthread_cond_init(&TQ.cv, NULL);
    if (triage_on && pthread_create(&triage_thr, NULL, triage_main, NULL) != 0) {
        plat_log(PLAT_WARN, "watchdog: cannot start triage forwarder; running with triage off");
        triage_on = 0;
    }
#endif
    if (plat_set_fifo(prio) != 0)
        plat_log(PLAT_WARN, "watchdog: SCHED_FIFO %d not permitted, running at default priority", prio);
    sl_log_sched("watchdog");

    sl_ewma_init(&det, alpha, z_on, z_off, warmup);
    q_push(Q_AUDIT, "watchdog|CONFIG|ewma_alpha=%g z_thresh=%.1f z_clear=%.1f warmup=%u\n", alpha, z_on, z_off, warmup);
    /* SPEC section 7.4: mode recorded once at start-up */
#ifdef SL_TRIAGE
    if (triage_on) q_push(Q_AUDIT, "watchdog|CONFIG|triage=on model=%s\n", SL_TRIAGE_MODEL_SHA12);
    else
#endif
    q_push(Q_AUDIT, "watchdog|CONFIG|triage=off\n");
    plat_log(PLAT_INFO, "watchdog: listening on '%s', audit=%s", chan_name, audit_path);

    for (;;) {
        double z = 0.0;
        sl_ewma_event ev;
        n = plat_recv(ch, &m, sizeof m);
        if (n == -1) {
            if (++bad_msgs % 100 == 1) plat_log(PLAT_WARN, "watchdog: recv failed: %s", strerror(errno));
            continue;
        }
        if (n != (int)sizeof m || m.magic != SL_SAMPLE_MAGIC) { bad_msgs++; continue; }
        if (m.flags & SL_SAMPLE_F_END) break;

        samples++;
        if (last_seq && m.seq > last_seq + 1) lost += m.seq - last_seq - 1;
        last_seq = m.seq;
        if (m.late) { win_miss++; misses++; }

        ev = sl_ewma_update(&det, m.value, &z);
        if (ev == SL_EV_ALARM) {
            /* The alarm is raised here, in the same period as the sample (SPEC section 1). */
            uint64_t raised = plat_now_ns();
            unsigned long long lat_us = raised > m.t_ns ? (raised - m.t_ns) / 1000ULL : 0;
            alarm_id++;
            alarms++;
            q_push(Q_CONSOLE, "ALARM alarm_id=%u seq=%llu value=%.2f z=%.1f latency_us=%llu\n",
                   alarm_id, (unsigned long long)m.seq, m.value, z, lat_us);
            q_push(Q_AUDIT, "watchdog|ALARM|alarm_id=%u value=%.2f z=%.1f latency_us=%llu\n",
                   alarm_id, m.value, z, lat_us);
            q_push(Q_METRIC, "%llu,alarm_latency_us,%llu\n", (unsigned long long)plat_wall_ns(), lat_us);
        } else if (ev == SL_EV_CLEAR) {
            q_push(Q_CONSOLE, "ALARM_CLEAR alarm_id=%u seq=%llu\n", alarm_id, (unsigned long long)m.seq);
            q_push(Q_AUDIT, "watchdog|ALARM_CLEAR|alarm_id=%u\n", alarm_id);
        }
#ifdef SL_TRIAGE
        /* Triage capture runs only after the alarm above has been queued: memory copies, no I/O. */
        if (triage_on) {
            tr_ring[tr_pos] = (float)m.value;
            tr_pos = (tr_pos + 1) % SL_TRIAGE_PRE;
            if (tr_fill < SL_TRIAGE_PRE) tr_fill++;
            if (tr_collecting) {
                tr_req.post[tr_post++] = (float)m.value;
                if (tr_post == SL_TRIAGE_POST) { tq_push(&tr_req); tr_collecting = 0; }
                if (ev == SL_EV_ALARM) tr_busy++;   /* a new alarm while collecting: no TRIAGE record */
            } else if (ev == SL_EV_ALARM && tr_fill == SL_TRIAGE_PRE) {
                double sd = sqrt(det.var);   /* the baseline is frozen in alarm: state before this sample */
                memset(&tr_req, 0, sizeof tr_req);
                tr_req.magic = SL_TRIAGE_MAGIC;
                tr_req.alarm_id = alarm_id;
                tr_req.mu = det.mean;
                tr_req.sd = sd < det.min_std ? det.min_std : sd;
                tr_req.z = z;
                for (k = 0; k < SL_TRIAGE_PRE; k++) tr_req.pre[k] = tr_ring[(tr_pos + k) % SL_TRIAGE_PRE];
                tr_post = 0;
                tr_collecting = 1;
            } else if (ev == SL_EV_ALARM) tr_busy++;   /* alarm during warm-up fill: too little history */
        }
#endif

        win_n++;
        if (isfinite(m.value)) { win_sum += m.value; win_valid++; }   /* NaN/Inf: counted in invalid= */
        if (det.n > det.warmup && isfinite(z) && fabs(z) > win_maxz) win_maxz = fabs(z);   /* skip warm-up z */
        if (win_n == summary_every) {
            q_push(Q_AUDIT, "watchdog|SAMPLE_SUMMARY|n=%u mean=%.2f max_z=%.1f deadline_miss=%u invalid=%u\n",
                   win_n, win_valid ? win_sum / win_valid : 0.0, win_maxz, win_miss, det.n_invalid - invalid_seen);
            invalid_seen = det.n_invalid;
            q_push(Q_METRIC, "%llu,deadline_miss,%u\n", (unsigned long long)plat_wall_ns(), win_miss);
            win_n = 0; win_valid = 0; win_sum = 0.0; win_maxz = 0.0; win_miss = 0;
        }
    }

    if (win_n) {
        q_push(Q_AUDIT, "watchdog|SAMPLE_SUMMARY|n=%u mean=%.2f max_z=%.1f deadline_miss=%u invalid=%u\n",
               win_n, win_valid ? win_sum / win_valid : 0.0, win_maxz, win_miss, det.n_invalid - invalid_seen);
        q_push(Q_METRIC, "%llu,deadline_miss,%u\n", (unsigned long long)plat_wall_ns(), win_miss);
    }

#ifdef SL_TRIAGE
    if (triage_on) {   /* stop the forwarder; never wait more than 1 s for a stuck triage process */
        int tdone;
        if (tr_collecting) tr_busy++;   /* run ended inside a post window */
        pthread_mutex_lock(&TQ.mu);
        TQ.stop = 1;
        pthread_cond_broadcast(&TQ.cv);
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec += 1;
        while (!TQ.done && pthread_cond_timedwait(&TQ.cv, &TQ.mu, &deadline) == 0) {}
        tdone = TQ.done;
        pthread_mutex_unlock(&TQ.mu);
        if (tdone) pthread_join(triage_thr, NULL);
        else pthread_detach(triage_thr);
        plat_log(PLAT_INFO, "watchdog: triage sent=%llu failed=%llu queue_full=%llu not_captured=%llu",
                 TQ.sent, TQ.failed, TQ.dropped, tr_busy);
    }
#endif
    q_stop(&QO);
    pthread_join(other_thr, NULL);
    plat_chan_close(ch);
    if (metrics) fclose(metrics);

    /* Give the audit writer 2 s to drain. If auditlogd is hung, exit without it rather than hang. */
    q_stop(&QA);
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 2;
    pthread_mutex_lock(&QA.mu);
    while (!QA.done && pthread_cond_timedwait(&QA.cv, &QA.mu, &deadline) == 0) {}
    audit_done = QA.done;
    pthread_mutex_unlock(&QA.mu);

    plat_log(PLAT_INFO, "watchdog: done samples=%llu lost=%llu alarms=%llu deadline_miss=%llu bad_msgs=%llu "
             "console_queue_full=%llu", samples, lost, alarms, misses, bad_msgs, QO.dropped);
    if (!audit_done) {
        plat_log(PLAT_WARN, "watchdog: audit device blocked; exiting with %u audit events still queued "
                 "(audit_queue_full=%llu)", QA.count, QA.dropped);
        _exit(0);   /* the audit thread is stuck in write(); do not join it */
    }
    pthread_join(audit_thr, NULL);
    if (audit_fd != -1) close(audit_fd);
    plat_log(PLAT_INFO, "watchdog: audit_written=%llu audit_dropped=%llu (queue_full=%llu)",
             audit_written, audit_dropped_total + QA.dropped, QA.dropped);
    if (gap_unavail || QA.dropped != gap_qfull_seen)
        plat_log(PLAT_WARN, "watchdog: %llu audit events dropped at exit could not be recorded as AUDIT_GAP",
                 gap_unavail + (QA.dropped - gap_qfull_seen));
    return 0;
}
