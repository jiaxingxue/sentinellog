#!/usr/bin/env bash
# Copy QNX binaries to the running QEMU target and run the smoke test.
# Usage: scripts/run-qemu-demo.sh [ssh-target]   (default: root@<IP from mkqnximage --getip>)
# Writes target output to results/current/ for collect-results.sh.
# NOTE: adjust TARGET/port to your QEMU networking (see plan: user-mode networking uses -p 2222).
set -u
TARGET="${1:-root@$(cd ~/qnxvm 2>/dev/null && mkqnximage --getip 2>/dev/null)}"
SSH_OPTS="${SSH_OPTS:-}"
R=results/current
mkdir -p "$R"
B=build/qnx

echo "Target: $TARGET" | tee "$R/run.log"
scp $SSH_OPTS $B/test_core $B/auditlogd $B/chaincat $B/watchdog $B/sensor_sim "$TARGET:/tmp/" 2>&1 | tee -a "$R/run.log"

ssh $SSH_OPTS "$TARGET" 'uname -a' > "$R/uname.txt" 2>&1
echo "== test_core on QNX" | tee -a "$R/run.log"
ssh $SSH_OPTS "$TARGET" '/tmp/test_core' 2>&1 | tee -a "$R/run.log"

echo "== auditlogd smoke test" | tee -a "$R/run.log"
ssh $SSH_OPTS "$TARGET" 'mkdir -p /data/sentinellog; rm -f /data/sentinellog/audit.log; nohup /tmp/auditlogd -o /data/sentinellog/audit.log >/tmp/auditlogd.out 2>&1 & sleep 1; ls -l /dev/auditlog; echo "watchdog|ALARM|alarm_id=1 value=9.8 z=5.2 latency_us=0" > /dev/auditlog; echo "watchdog|ALARM_CLEAR|alarm_id=1" > /dev/auditlog; cat /dev/auditlog' 2>&1 | tee -a "$R/run.log"
# Alarm demo (agent B): sensor_sim (SCHED_FIFO 40, 100 Hz) -> watchdog (SCHED_FIFO 30) -> /dev/auditlog.
# 3000 samples = 30 s, one injected excursion at sample 1500. Demo settings chosen by Chris: alpha 0.05,
# z 5.0 (the CONFIG record shows them). The watchdog exits when sensor_sim sends its END message.
echo "== watchdog + sensor_sim demo" | tee -a "$R/run.log"
ssh $SSH_OPTS "$TARGET" 'rm -f /data/sentinellog/metrics.csv; /tmp/watchdog -A 0.05 -z 5.0 -m /data/sentinellog/metrics.csv & WD=$!; sleep 1; /tmp/sensor_sim -n 3000 -s 7 -F 1500:50:2.0; wait $WD; echo "watchdog exit=$?"' 2>&1 | tee -a "$R/run.log"
scp $SSH_OPTS "$TARGET:/data/sentinellog/metrics.csv" "$R/metrics.csv" 2>&1 | tee -a "$R/run.log"

# Record the chain head that auditlogd itself reports (SPEC section 3 status line "seq=<n> head=<hash>")
# as "AUDITLOG_STATUS seq=<n> head=<hash>" in run.log. verify.py reads the last such line from the
# run.log next to audit.log and compares the log's tail against it (catches tail truncation/rewrites).
# Keep this AFTER the last audit write of the run (stop watchdog/sensor_sim first), or verify.py
# will report EXTRA_RECORDS.
echo "== auditlogd head (cat /dev/auditlog)" | tee -a "$R/run.log"
STATUS=$(ssh $SSH_OPTS "$TARGET" 'cat /dev/auditlog' 2>&1 | grep -m1 'head=')
if [ -n "$STATUS" ]; then
  echo "AUDITLOG_STATUS $STATUS" | tee -a "$R/run.log"
else
  echo "WARNING: no status line from /dev/auditlog; tail check skipped" | tee -a "$R/run.log"
fi
ssh $SSH_OPTS "$TARGET" 'pidin -p auditlogd' > "$R/pidin.txt" 2>&1
scp $SSH_OPTS "$TARGET:/data/sentinellog/audit.log" "$R/audit.log" 2>&1 | tee -a "$R/run.log"
# auditlogd runs detached (nohup, own stdout/stderr) so ssh does not hang; fetch its output for B.
scp $SSH_OPTS "$TARGET:/tmp/auditlogd.out" "$R/auditlogd.out" 2>&1 | tee -a "$R/run.log"

echo "== host verification" | tee -a "$R/run.log"
python3 host/verify.py "$R/audit.log" --report "$R/report.html" 2>&1 | tee -a "$R/run.log"
