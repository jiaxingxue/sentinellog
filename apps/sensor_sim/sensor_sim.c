/* sensor_sim - SentinelLog periodic sensor simulator (docs/SPEC.md section 1).
 *
 * Samples every period (default 10 ms = 100 Hz) on a periodic timer from plat.h and sends each
 * sample to the watchdog over plat_chan. Portable C99 + plat.h: on QNX the timer is a pulse
 * timer and the channel is name_open()/MsgSend() (platform/plat_qnx.c); on Linux they are
 * clock_nanosleep and a UNIX datagram socket (platform/plat_posix.c, dev stand-in only).
 *
 * Signal: baseline + Gaussian noise, with optional injected faults (-F), or a replay of a CSV
 * file (-r, the last field of each numeric line is the value).
 *
 * Usage: sensor_sim [-n samples] [-p period_us] [-s seed] [-b baseline] [-N noise_sd]
 *                   [-F start:len:delta]... [-r file.csv] [-c channel] [-P prio]
 */
#include "../../platform/plat.h"
#include "../common/sl_msg.h"
#include "../common/sl_sched.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAX_FAULTS 8
#define SENSOR_PRIO 40   /* SPEC section 1: SCHED_FIFO 40 */

typedef struct { uint64_t start, len; double delta; } fault_t;

static uint64_t rng_state = 0x9E3779B97F4A7C15ULL;

static double rng_uniform(void) {   /* xorshift64*, in (0,1) */
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return ((double)((rng_state * 0x2545F4914F6CDD1DULL) >> 11) + 0.5) / 9007199254740992.0;
}

static double rng_gauss(void) {      /* Box-Muller */
    double u1 = rng_uniform(), u2 = rng_uniform();
    return sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2);
}

static void sleep_ms(long ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

/* Next value from a replay file: last comma-separated field of the next numeric line. */
static int replay_next(FILE *f, double *v) {
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *field = strrchr(line, ',');
        char *end;
        field = field ? field + 1 : line;
        *v = strtod(field, &end);
        if (end != field) return 0;   /* skip headers and blank lines */
    }
    return -1;
}

static void usage(void) {
    fprintf(stderr, "usage: sensor_sim [-n samples] [-p period_us] [-s seed] [-b baseline] [-N noise_sd]\n"
                    "                  [-F start:len:delta]... [-r file.csv] [-c channel] [-P prio]\n");
}

int main(int argc, char **argv) {
    const char *chan_name = SL_CHAN_WATCHDOG, *replay_path = NULL;
    uint64_t nsamples = 0, period_us = 10000, seq, misses = 0, send_fail = 0;
    double baseline = 4.0, noise_sd = 0.1;
    fault_t faults[MAX_FAULTS];
    int nfaults = 0, prio = SENSOR_PRIO, opt, i, tries;
    FILE *replay = NULL;
    plat_chan *ch = NULL;
    sl_sample_msg m;

    while ((opt = getopt(argc, argv, "n:p:s:b:N:F:r:c:P:h")) != -1) {
        switch (opt) {
        case 'n': nsamples = strtoull(optarg, NULL, 10); break;
        case 'p': period_us = strtoull(optarg, NULL, 10); break;
        case 's': rng_state ^= strtoull(optarg, NULL, 10) * 0x9E3779B97F4A7C15ULL; if (!rng_state) rng_state = 1; break;
        case 'b': baseline = strtod(optarg, NULL); break;
        case 'N': noise_sd = strtod(optarg, NULL); break;
        case 'F': {
            unsigned long long s, l;
            double d;
            if (nfaults >= MAX_FAULTS || sscanf(optarg, "%llu:%llu:%lf", &s, &l, &d) != 3) { usage(); return 2; }
            faults[nfaults].start = s; faults[nfaults].len = l; faults[nfaults].delta = d;
            nfaults++;
            break;
        }
        case 'r': replay_path = optarg; break;
        case 'c': chan_name = optarg; break;
        case 'P': prio = atoi(optarg); break;
        default: usage(); return 2;
        }
    }
    if (period_us == 0) { usage(); return 2; }
    if (replay_path && (replay = fopen(replay_path, "r")) == NULL) {
        plat_log(PLAT_ERR, "sensor_sim: cannot open %s: %s", replay_path, strerror(errno));
        return 1;
    }

    /* The watchdog may start a moment after us: retry for up to 5 s. */
    for (tries = 0; tries < 50 && (ch = plat_chan_connect(chan_name)) == NULL; tries++) sleep_ms(100);
    if (!ch) { plat_log(PLAT_ERR, "sensor_sim: no channel '%s': %s", chan_name, strerror(errno)); return 1; }

    if (plat_set_fifo(prio) != 0)
        plat_log(PLAT_WARN, "sensor_sim: SCHED_FIFO %d not permitted, running at default priority", prio);
    sl_log_sched("sensor_sim");
    if (plat_periodic_start(period_us * 1000ULL) != 0) {
        plat_log(PLAT_ERR, "sensor_sim: periodic timer failed: %s", strerror(errno));
        return 1;
    }
    plat_log(PLAT_INFO, "sensor_sim: period=%lluus samples=%llu faults=%d replay=%s",
             (unsigned long long)period_us, (unsigned long long)nsamples, nfaults, replay_path ? replay_path : "none");

    for (seq = 1; nsamples == 0 || seq <= nsamples; seq++) {
        int late = plat_periodic_wait();
        double v;
        memset(&m, 0, sizeof m);
        m.magic = SL_SAMPLE_MAGIC;
        m.seq = seq;
        m.late = late > 0 ? (uint32_t)late : 0;
        if (late > 0) misses++;
        if (replay) {
            if (replay_next(replay, &v) != 0) break;
        } else {
            v = baseline + noise_sd * rng_gauss();
        }
        for (i = 0; i < nfaults; i++)
            if (seq >= faults[i].start && seq < faults[i].start + faults[i].len) {
                v += faults[i].delta;
                m.flags |= SL_SAMPLE_F_FAULT;
            }
        m.value = v;
        m.t_ns = plat_now_ns();
        if (plat_send(ch, &m, sizeof m) != 0) {
            /* The sampler never stops for a missing consumer; it reconnects every 100 failures. */
            if (++send_fail % 100 == 1) plat_log(PLAT_WARN, "sensor_sim: send failed: %s", strerror(errno));
            if (send_fail % 100 == 0) {
                plat_chan *n = plat_chan_connect(chan_name);
                if (n) { plat_chan_close(ch); ch = n; }
            }
        }
    }

    memset(&m, 0, sizeof m);
    m.magic = SL_SAMPLE_MAGIC;
    m.flags = SL_SAMPLE_F_END;
    m.seq = seq;
    m.t_ns = plat_now_ns();
    plat_send(ch, &m, sizeof m);
    plat_chan_close(ch);
    if (replay) fclose(replay);
    plat_log(PLAT_INFO, "sensor_sim: done samples=%llu deadline_miss=%llu send_fail=%llu",
             (unsigned long long)(seq - 1), (unsigned long long)misses, (unsigned long long)send_fail);
    return 0;
}
