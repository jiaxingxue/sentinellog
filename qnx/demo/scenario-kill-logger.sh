#!/usr/bin/env bash
# Window 3 demo scenario: kill auditlogd while the watchdog keeps alarming. Run from the repo root
# with QEMU running. Results: results/current/kill-logger/  (takes about 35 s)
cd "$(dirname "$0")/../.." || exit 1
. qnx/demo/common.sh
scenario_init kill-logger
push
log "== on target: kill -9 auditlogd at t=12s, alarm at t=18s, restart at t=22s"
on_target 'sh /tmp/sl_kill_logger.sh'
fetch_and_verify /data/sentinellog/kill-logger
check "chain intact across the kill and restart"            grep -q 'CHAIN INTACT' "$R/run.log"
check "alarm 1 (sample 800) before the kill"                 grep -q 'ALARM alarm_id=1 seq=800 ' "$R/watchdog.out"
check "alarm 2 (sample 1800) fired while auditlogd was down" grep -q 'ALARM alarm_id=2 seq=1800 ' "$R/watchdog.out"
check "auditlogd restart resumed the chain"                  grep -q '"type":"BOOT","msg":"auditlogd start pid=[0-9]* resumed seq=' "$R/audit.log"
check "gap recorded as AUDIT_GAP"                            grep -q '"type":"AUDIT_GAP","msg":"dropped=[1-9][0-9]* reason=auditlogd_unavailable' "$R/audit.log"
check "sensor_sim: 0 deadline misses"                        grep -q 'deadline_miss=0 ' "$R/sensor_sim.out"
log "gap: $(grep -o '"msg":"dropped=[^"]*"' "$R/audit.log" | head -1)"
log "== kill-logger: $FAILS check(s) failed"
exit $FAILS
