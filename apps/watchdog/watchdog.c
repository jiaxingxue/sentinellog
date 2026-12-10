/* watchdog - SentinelLog real-time EWMA/z-score anomaly watchdog (docs/SPEC.md sections 1-3, 5).
 *
 * Receives samples from sensor_sim over plat_chan, runs core/ewma.c on each one and raises the
 * alarm in the same period. Events go to the audit log (/dev/auditlog on QNX) as one
 * "<src>|<type>|<msg>\n" write per event (SPEC section 3).
 *
 * The alarm path must not depend on auditlogd (SPEC section 1). So the receive loop never does
 * I/O itself: it only copies event text into a fixed in-memory queue. A separate, lower-priority
 * writer thread drains the queue to the audit device, the metrics file and stdout:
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
 * Usage: watchdog [-a audit_path] [-m metrics.csv] [-c channel] [-A alpha] [-z z_on] [-Z z_off]
 *                 [-w warmup] [-S summary_every] [-P prio] [-W writer_prio]
 */
#include "../../core/ewma.h"
#include "../../platform/plat.h"
#include "../common/sl_msg.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define WATCHDOG_PRIO 30   /* SPEC section 1: SCHED_FIFO 30 */
#define WRITER_PRIO   20   /* below the alarm path; same as auditlogd */
#define Q_LEN         256
#define Q_TEXT        520  /* one audit event is at most 512 bytes (SPEC section 3) */
#define RETRY_NS      200000000ULL  /* reopen the audit device at most every 200 ms */

enum { Q_AUDIT = 0, Q_METRIC = 1, Q_CONSOLE = 2 };

typedef struct { int kind; char text[Q_TEXT]; } q_item;

static struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    q_item items[Q_LEN];
    unsigned head, count;
    int stop;
    unsigned long long dropped_audit_qfull, dropped_other_qfull;   /* guarded by mu */
} Q = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, {{0, {0}}}, 0, 0, 0, 0, 0 };

static const char *audit_path = "/dev/auditlog";
static const char *metrics_path = NULL;
static int writer_prio = WRITER_PRIO;

/* ---- alarm path side: never blocks on I/O ---- */

static void q_push(int kind, const char *fmt, ...) {
    va_list ap;
    q_item *it;
    pthread_mutex_lock(&Q.mu);   /* held only for a bounded copy */
    if (Q.count == Q_LEN) {
        if (kind == Q_AUDIT) Q.dropped_audit_qfull++; else Q.dropped_other_qfull++;
        pthread_mutex_unlock(&Q.mu);
        return;
    }
    it = &Q.items[(Q.head + Q.count) % Q_LEN];
    it->kind = kind;
    va_start(ap, fmt);
    vsnprintf(it->text, sizeof it->text, fmt, ap);
    va_end(ap);
    Q.count++;
    pthread_cond_signal(&Q.cv);
    pthread_mutex_unlock(&Q.mu);
}

/* ---- writer thread: all I/O happens here ---- */

static int audit_fd = -1;
static uint64_t next_retry_ns = 0;
static unsigned long long gap_unavail = 0;     /* drops since the last AUDIT_GAP record */
static unsigned long long gap_qfull_seen = 0;  /* Q.dropped_audit_qfull already reported */
static unsigned long long audit_written = 0, audit_dropped_total = 0;
static FILE *metrics = NULL;

/* One write() = one event (SPEC section 3). Returns 0 if the event reached the device. */
static int audit_write_raw(const char *line) {
    size_t len = strlen(line);
    ssize_t n;
    if (audit_fd == -1) {
        uint64_t now = plat_now_ns();
        if (now < next_retry_ns) return -1;
        /* POSIX open(); O_NONBLOCK asks the device not to block. On QNX the write is still a
         * synchronous MsgSend to auditlogd, which is why it runs on this thread and not the
         * alarm path. QNX 8.0 Library Reference: open()
         * https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/o/open.html */
        audit_fd = open(audit_path, O_WRONLY | O_NONBLOCK);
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
    pthread_mutex_lock(&Q.mu);
    qfull = Q.dropped_audit_qfull;
    pthread_mutex_unlock(&Q.mu);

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

static void *writer_main(void *arg) {
    q_item it;
    (void)arg;
    if (plat_set_fifo(writer_prio) != 0)
        plat_log(PLAT_WARN, "watchdog: writer SCHED_FIFO %d not permitted", writer_prio);
    for (;;) {
        pthread_mutex_lock(&Q.mu);
        while (Q.count == 0 && !Q.stop) pthread_cond_wait(&Q.cv, &Q.mu);
        if (Q.count == 0) { pthread_mutex_unlock(&Q.mu); break; }
        it = Q.items[Q.head];
        Q.head = (Q.head + 1) % Q_LEN;
        Q.count--;
        pthread_mutex_unlock(&Q.mu);

        switch (it.kind) {
        case Q_AUDIT:   audit_write(it.text); break;
        case Q_METRIC:  if (metrics) { fputs(it.text, metrics); fflush(metrics); } break;
        case Q_CONSOLE: fputs(it.text, stdout); fflush(stdout); break;
        }
    }
    return NULL;
}

/* ---- main: receive loop = alarm path ---- */

static void usage(void) {
    fprintf(stderr, "usage: watchdog [-a audit_path] [-m metrics.csv] [-c channel] [-A alpha] [-z z_on]\n"
                    "                [-Z z_off] [-w warmup] [-S summary_every] [-P prio] [-W writer_prio]\n");
}

int main(int argc, char **argv) {
    const char *chan_name = SL_CHAN_WATCHDOG;
    double alpha = 0.05, z_on = 4.0, z_off = 2.0;
    unsigned warmup = 50, summary_every = 100;
    int prio = WATCHDOG_PRIO, opt, n;
    plat_chan *ch;
    pthread_t writer;
    sl_ewma det;
    sl_sample_msg m;
    /* per-summary window */
    unsigned win_n = 0, win_miss = 0;
    double win_sum = 0.0, win_maxz = 0.0;
    /* run totals */
    unsigned long long samples = 0, alarms = 0, misses = 0, bad_msgs = 0, lost = 0, last_seq = 0;
    unsigned alarm_id = 0;

    while ((opt = getopt(argc, argv, "a:m:c:A:z:Z:w:S:P:W:h")) != -1) {
        switch (opt) {
        case 'a': audit_path = optarg; break;
        case 'm': metrics_path = optarg; break;
        case 'c': chan_name = optarg; break;
        case 'A': alpha = strtod(optarg, NULL); break;
        case 'z': z_on = strtod(optarg, NULL); break;
        case 'Z': z_off = strtod(optarg, NULL); break;
        case 'w': warmup = (unsigned)strtoul(optarg, NULL, 10); break;
        case 'S': summary_every = (unsigned)strtoul(optarg, NULL, 10); break;
        case 'P': prio = atoi(optarg); break;
        case 'W': writer_prio = atoi(optarg); break;
        default: usage(); return 2;
        }
    }
    if (!(alpha > 0.0 && alpha <= 1.0) || summary_every == 0) { usage(); return 2; }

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
    if (pthread_create(&writer, NULL, writer_main, NULL) != 0) {
        plat_log(PLAT_ERR, "watchdog: cannot start writer thread");
        return 1;
    }
    if (plat_set_fifo(prio) != 0)
        plat_log(PLAT_WARN, "watchdog: SCHED_FIFO %d not permitted, running at default priority", prio);

    sl_ewma_init(&det, alpha, z_on, z_off, warmup);
    q_push(Q_AUDIT, "watchdog|CONFIG|ewma_alpha=%.3f z_thresh=%.1f z_clear=%.1f warmup=%u\n", alpha, z_on, z_off, warmup);
    q_push(Q_AUDIT, "watchdog|CONFIG|triage=off\n");   /* SPEC section 7.4: mode recorded once at start-up */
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

        win_n++;
        win_sum += m.value;
        if (det.n > det.warmup && fabs(z) > win_maxz) win_maxz = fabs(z);   /* skip warm-up z */
        if (win_n == summary_every) {
            q_push(Q_AUDIT, "watchdog|SAMPLE_SUMMARY|n=%u mean=%.2f max_z=%.1f deadline_miss=%u\n",
                   win_n, win_sum / win_n, win_maxz, win_miss);
            q_push(Q_METRIC, "%llu,deadline_miss,%u\n", (unsigned long long)plat_wall_ns(), win_miss);
            win_n = 0; win_sum = 0.0; win_maxz = 0.0; win_miss = 0;
        }
    }

    if (win_n) {
        q_push(Q_AUDIT, "watchdog|SAMPLE_SUMMARY|n=%u mean=%.2f max_z=%.1f deadline_miss=%u\n",
               win_n, win_sum / win_n, win_maxz, win_miss);
        q_push(Q_METRIC, "%llu,deadline_miss,%u\n", (unsigned long long)plat_wall_ns(), win_miss);
    }

    pthread_mutex_lock(&Q.mu);
    Q.stop = 1;
    pthread_cond_signal(&Q.cv);
    pthread_mutex_unlock(&Q.mu);
    pthread_join(writer, NULL);

    plat_chan_close(ch);
    if (metrics) fclose(metrics);
    if (audit_fd != -1) close(audit_fd);
    plat_log(PLAT_INFO, "watchdog: done samples=%llu lost=%llu alarms=%llu deadline_miss=%llu "
             "audit_written=%llu audit_dropped=%llu queue_full_dropped=%llu bad_msgs=%llu",
             samples, lost, alarms, misses, audit_written,
             audit_dropped_total + Q.dropped_audit_qfull, Q.dropped_audit_qfull + Q.dropped_other_qfull, bad_msgs);
    if (gap_unavail || Q.dropped_audit_qfull != gap_qfull_seen)
        plat_log(PLAT_WARN, "watchdog: %llu audit events dropped at exit could not be recorded as AUDIT_GAP",
                 gap_unavail + (Q.dropped_audit_qfull - gap_qfull_seen));
    return 0;
}
