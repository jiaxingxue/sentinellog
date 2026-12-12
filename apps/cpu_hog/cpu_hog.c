/* cpu_hog - SentinelLog demo load generator (docs/SPEC.md section 1: SCHED_OTHER).
 *
 * Spins N threads in a busy loop for T seconds so the demo can show that the SCHED_FIFO sampler
 * and watchdog keep their 10 ms period under full CPU load. It measures only our own software
 * (deadline_miss and alarm_latency_us from the watchdog); it is not an OS benchmark.
 *
 * Usage: cpu_hog [-n threads] [-t seconds] [-P fifo_prio]
 *   -n  busy threads (default 2, one per QEMU vCPU in scripts/run-qemu-usernet.sh)
 *   -t  run time in seconds (default 30; 0 = until killed)
 *   -P  run the hog at SCHED_FIFO <prio> instead of the default policy (to show what happens
 *       when load outranks the sampler; default: not set, i.e. ordinary time-shared priority)
 */
#include "../../platform/plat.h"
#include "../common/sl_sched.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define MAX_THREADS 16

static uint64_t end_ns;      /* 0 = run forever */
static int fifo_prio = 0;

static void *spin(void *arg) {
    volatile uint64_t x = 0;
    (void)arg;
    if (fifo_prio > 0 && plat_set_fifo(fifo_prio) != 0)
        plat_log(PLAT_WARN, "cpu_hog: SCHED_FIFO %d not permitted", fifo_prio);
    for (;;) {
        uint32_t i;
        for (i = 0; i < 1000000u; i++) x += i;   /* pure CPU work, no syscalls */
        if (end_ns && plat_now_ns() >= end_ns) break;
    }
    return NULL;
}

int main(int argc, char **argv) {
    int nthreads = 2, seconds = 30, opt, i;
    pthread_t th[MAX_THREADS];

    while ((opt = getopt(argc, argv, "n:t:P:h")) != -1) {
        switch (opt) {
        case 'n': nthreads = atoi(optarg); break;
        case 't': seconds = atoi(optarg); break;
        case 'P': fifo_prio = atoi(optarg); break;
        default:
            fprintf(stderr, "usage: cpu_hog [-n threads] [-t seconds] [-P fifo_prio]\n");
            return 2;
        }
    }
    if (nthreads < 1 || nthreads > MAX_THREADS || seconds < 0) {
        fprintf(stderr, "cpu_hog: threads must be 1..%d and seconds >= 0\n", MAX_THREADS);
        return 2;
    }
    end_ns = seconds ? plat_now_ns() + (uint64_t)seconds * 1000000000ULL : 0;
    if (fifo_prio > 0 && plat_set_fifo(fifo_prio) != 0)
        plat_log(PLAT_WARN, "cpu_hog: SCHED_FIFO %d not permitted", fifo_prio);
    sl_log_sched("cpu_hog");
    plat_log(PLAT_INFO, "cpu_hog: %d busy thread(s) for %d s", nthreads, seconds);
    for (i = 0; i < nthreads; i++)
        if (pthread_create(&th[i], NULL, spin, NULL) != 0) { plat_log(PLAT_ERR, "cpu_hog: pthread_create failed"); return 1; }
    for (i = 0; i < nthreads; i++) pthread_join(th[i], NULL);
    plat_log(PLAT_INFO, "cpu_hog: done");
    return 0;
}
