/* triage - SentinelLog optional advisory triage process (docs/SPEC.md section 7). TRIAGE=1 builds only.
 *
 * Attaches the "triage" plat_chan, receives one sl_triage_req per alarm from the watchdog (sent
 * after the alarm was raised and logged), runs the exported decision tree and writes one record
 * per alarm to the audit device:
 *   triage|TRIAGE|alarm_id=<n> class=<CLASS> conf=<0.00-1.00> model=<sha256-12> triage_us=<n>[ review=human]
 *
 * The label is an advisory hint for human review, not a diagnosis. This process runs at
 * SCHED_FIFO 10, below sensor_sim (40), watchdog (30) and auditlogd (20), so it can only use CPU
 * time the alarm path does not need, and the watchdog never waits for it.
 *
 * Portable C99 + plat.h. On QNX, plat_recv() is MsgReceive() and the reply goes back at once
 * (platform/plat_qnx.c), so the watchdog's forwarder thread is released before inference starts.
 *
 * Usage: triage [-a audit_path] [-c channel] [-P prio]
 *   Exits when the watchdog sends its end-of-run request (alarm_id 0), or on SIGINT/SIGTERM.
 */
#include "../../platform/plat.h"
#include "../../triage/triage_feat.h"
#include "../common/sl_sched.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TRIAGE_PRIO 10   /* SPEC section 1: SCHED_FIFO 10 */

static int audit_fd = -1;

/* One write() = one audit event (SPEC section 3). Reopens the device once if it went away.
 * open()/write(): QNX 8.0 Library Reference
 * https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/o/open.html */
static int audit_write(const char *path, const char *line) {
    size_t len = strlen(line);
    int tries;
    for (tries = 0; tries < 2; tries++) {
        if (audit_fd == -1 && (audit_fd = open(path, O_WRONLY | O_NONBLOCK)) == -1) return -1;
        if (write(audit_fd, line, len) == (ssize_t)len) return 0;
        close(audit_fd);
        audit_fd = -1;
    }
    return -1;
}

static void usage(void) { fprintf(stderr, "usage: triage [-a audit_path] [-c channel] [-P prio]\n"); }

int main(int argc, char **argv) {
    const char *audit_path = "/dev/auditlog", *chan_name = SL_CHAN_TRIAGE;
    int prio = TRIAGE_PRIO, opt, n;
    unsigned long long handled = 0, unclassified = 0, review = 0, audit_fail = 0, bad = 0, max_us = 0;
    plat_chan *ch;
    sl_triage_req r;

    while ((opt = getopt(argc, argv, "a:c:P:h")) != -1) {
        switch (opt) {
        case 'a': audit_path = optarg; break;
        case 'c': chan_name = optarg; break;
        case 'P': prio = atoi(optarg); break;
        default: usage(); return 2;
        }
    }
    signal(SIGPIPE, SIG_IGN);
    if ((ch = plat_chan_server(chan_name)) == NULL) {
        plat_log(PLAT_ERR, "triage: cannot attach channel '%s': %s", chan_name, strerror(errno));
        return 1;
    }
    if (plat_set_fifo(prio) != 0)
        plat_log(PLAT_WARN, "triage: SCHED_FIFO %d not permitted, running at default priority", prio);
    sl_log_sched("triage");
    plat_log(PLAT_INFO, "triage: advisory only, model=%s, listening on '%s', audit=%s, prio=%d",
             SL_TRIAGE_MODEL_SHA12, chan_name, audit_path, prio);

    for (;;) {
        double f[SL_TRIAGE_NFEAT], conf = 0.0;
        uint64_t t0, t1;
        unsigned long long us;
        int cls;
        char line[256];
        n = plat_recv(ch, &r, sizeof r);
        if (n != (int)sizeof r || r.magic != SL_TRIAGE_MAGIC) { bad++; continue; }
        if (r.alarm_id == 0) break;   /* end of run */

        t0 = plat_now_ns();
        sl_triage_features(&r, f);
        cls = sl_triage_classify(f, &conf);
        t1 = plat_now_ns();
        us = (t1 - t0) / 1000ULL;   /* triage_us: SPEC section 5, our own inference time */
        if (us > max_us) max_us = us;
        sl_triage_format(line, sizeof line, r.alarm_id, cls, conf, us);
        if (strstr(line, "UNCLASSIFIED")) unclassified++;
        if (strstr(line, "review=human")) review++;
        handled++;
        fputs(line + strlen("triage|"), stdout);   /* console: "TRIAGE|alarm_id=..." */
        fflush(stdout);
        if (audit_write(audit_path, line) != 0) audit_fail++;
    }
    plat_chan_close(ch);
    if (audit_fd != -1) close(audit_fd);
    plat_log(PLAT_INFO, "triage: done alarms=%llu review=%llu unclassified=%llu max_triage_us=%llu "
             "audit_fail=%llu bad_msgs=%llu", handled, review, unclassified, max_us, audit_fail, bad);
    return 0;
}
