#!/usr/bin/env bash
# Window 3 demo scenario: CPU hog. Run from the repo root on the host after ./scripts/build-qnx.sh,
# with QEMU running (./scripts/run-qemu-usernet.sh). Results: results/current/cpu-hog/
# Shows our own metrics under load: sensor_sim deadline_miss and watchdog alarm_latency_us while two
# busy threads run at default priority. Not a QNX benchmark; nothing here is compared with another OS.
cd "$(dirname "$0")/../.." || exit 1
. qnx/demo/common.sh
scenario_init cpu-hog
push
log "== on target: auditlogd + watchdog + cpu_hog x2 + sensor_sim (30 s)"
on_target 'sh /tmp/sl_cpu_hog.sh'
fetch_and_verify /data/sentinellog/cpu-hog
check "chain intact and head matches auditlogd"       grep -q 'CHAIN INTACT' "$R/run.log"
check "cpu_hog ran (2 busy threads)"                   grep -q 'cpu_hog: 2 busy thread' "$R/cpu_hog.out"
check "injected excursion alarmed at sample 1500"      grep -q 'ALARM alarm_id=[0-9]* seq=1500 ' "$R/watchdog.out"
check "sensor_sim: 0 deadline misses under load"       grep -q 'deadline_miss=0 ' "$R/sensor_sim.out"
check "watchdog: 0 samples lost"                       grep -q 'lost=0 ' "$R/watchdog.out"
# Priorities as pidin saw them mid-run (prio column "40f" = 40, SCHED_FIFO). The start-up log lines
# alone are not enough: in W3 they said 40/30 while pidin showed 10f (pulse/message priority).
check "pidin mid-run: sensor_sim at 40f"               grep -Eq 'sensor_sim +40f ' "$R/pidin.txt"
check "pidin mid-run: watchdog alarm thread at 30f"    grep -Eq '^ *[0-9]+ +1 +[^ ]*watchdog +30f ' "$R/pidin.txt"
check "pidin mid-run: auditlogd at 20f"                grep -Eq 'auditlogd +20f ' "$R/pidin.txt"
log "alarm latency (us): $(grep -o 'latency_us=[0-9]*' "$R/watchdog.out" | tr '\n' ' ')"
log "== cpu-hog: $FAILS check(s) failed"
exit $FAILS
