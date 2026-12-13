#!/usr/bin/env bash
# Copy QNX binaries to the running QEMU target and run the smoke test.
# Usage: scripts/run-qemu-demo.sh [--triage|--no-triage] [ssh-target]   (default: --no-triage, root@localhost)
# --triage needs a TRIAGE=1 build (TRIAGE=1 ./scripts/build-qnx.sh) and adds the advisory-triage replay
# (docs/SPEC.md section 7.4). With --no-triage the triage process is never started.
# Default networking is QEMU user-mode with sshd forwarded to localhost:2222, as started by
# scripts/run-qemu-usernet.sh (what works in WSL2; see results/2026-12-11-w1/).
# Override the port with SL_SSH_PORT=22 for bridge networking.
# Writes target output to results/current/ for collect-results.sh.
set -u
TRIAGE_RUN=0
case "${1:-}" in
  --triage) TRIAGE_RUN=1; shift ;;
  --no-triage) shift ;;
esac
TARGET="${1:-root@localhost}"
PORT="${SL_SSH_PORT:-2222}"
# LogLevel=ERROR keeps OpenSSH's post-quantum key-exchange warning out of the result files.
SSH="ssh -p $PORT -o LogLevel=ERROR"
SCP="scp -P $PORT -o LogLevel=ERROR"
R=results/current
mkdir -p "$R"
B=build/qnx

echo "Target: $TARGET port $PORT triage=$([ $TRIAGE_RUN = 1 ] && echo on || echo off)" | tee "$R/run.log"
# Stop processes left from an earlier run: scp cannot overwrite a running /tmp/auditlogd (W3 note).
$SSH "$TARGET" 'for p in triage sensor_sim watchdog cpu_hog auditlogd; do slay -f $p >/dev/null 2>&1; done; sleep 1; true' 2>&1 | tee -a "$R/run.log"
$SCP $B/test_core $B/auditlogd $B/chaincat $B/watchdog $B/sensor_sim "$TARGET:/tmp/" 2>&1 | tee -a "$R/run.log"

$SSH "$TARGET" 'uname -a' > "$R/uname.txt" 2>&1
echo "== test_core on QNX" | tee -a "$R/run.log"
$SSH "$TARGET" '/tmp/test_core' 2>&1 | tee -a "$R/run.log"

echo "== auditlogd smoke test" | tee -a "$R/run.log"
$SSH "$TARGET" 'mkdir -p /data/sentinellog; rm -f /data/sentinellog/audit.log; nohup /tmp/auditlogd -o /data/sentinellog/audit.log >/tmp/auditlogd.out 2>&1 & sleep 1; ls -l /dev/auditlog; echo "watchdog|ALARM|alarm_id=1 value=9.8 z=5.2 latency_us=0" > /dev/auditlog; echo "watchdog|ALARM_CLEAR|alarm_id=1" > /dev/auditlog; cat /dev/auditlog' 2>&1 | tee -a "$R/run.log"
# Alarm demo (agent B): sensor_sim (SCHED_FIFO 40, 100 Hz) -> watchdog (SCHED_FIFO 30) -> /dev/auditlog.
# 3000 samples = 30 s, one injected excursion at sample 1500. Demo settings chosen by Chris: alpha 0.05,
# z 5.0 (the CONFIG record shows them). The watchdog exits when sensor_sim sends its END message.
echo "== watchdog + sensor_sim demo" | tee -a "$R/run.log"
$SSH "$TARGET" 'rm -f /data/sentinellog/metrics.csv; /tmp/watchdog -A 0.05 -z 5.0 -m /data/sentinellog/metrics.csv & WD=$!; sleep 1; /tmp/sensor_sim -n 3000 -s 7 -F 1500:50:2.0; wait $WD; echo "watchdog exit=$?"' 2>&1 | tee -a "$R/run.log"
$SCP "$TARGET:/data/sentinellog/metrics.csv" "$R/metrics.csv" 2>&1 | tee -a "$R/run.log"

if [ "$TRIAGE_RUN" = 1 ]; then
  # Advisory triage (SPEC section 7): golden test on the target, then replay one event per fault class
  # with the watchdog in -T mode and the low-priority triage process labelling each alarm afterwards.
  echo "== triage demo (advisory labels for human review; never changes an alarm)" | tee -a "$R/run.log"
  $SCP $B/triage $B/test_triage triage/golden.csv data/triage_demo.csv "$TARGET:/tmp/" 2>&1 | tee -a "$R/run.log"
  $SSH "$TARGET" '/tmp/test_triage /tmp/golden.csv' 2>&1 | tee -a "$R/run.log"
  $SSH "$TARGET" 'nohup /tmp/triage >/tmp/triage.out 2>&1 & TP=$!; sleep 1; /tmp/watchdog -T -A 0.05 -z 5.0 & WD=$!; sleep 1; /tmp/sensor_sim -r /tmp/triage_demo.csv; wait $WD; echo "watchdog(-T) exit=$?"; sleep 1; kill $TP 2>/dev/null; cat /tmp/triage.out' 2>&1 | tee -a "$R/run.log"
fi

# Record the chain head that auditlogd itself reports (SPEC section 3 status line "seq=<n> head=<hash>")
# as "AUDITLOG_STATUS seq=<n> head=<hash>" in run.log. verify.py reads the last such line from the
# run.log next to audit.log and compares the log's tail against it (catches tail truncation/rewrites).
# Keep this AFTER the last audit write of the run (stop watchdog/sensor_sim first), or verify.py
# will report EXTRA_RECORDS.
echo "== auditlogd head (cat /dev/auditlog)" | tee -a "$R/run.log"
STATUS=$($SSH "$TARGET" 'cat /dev/auditlog' 2>&1 | grep -m1 'head=')
if [ -n "$STATUS" ]; then
  echo "AUDITLOG_STATUS $STATUS" | tee -a "$R/run.log"
else
  echo "WARNING: no status line from /dev/auditlog; tail check skipped" | tee -a "$R/run.log"
fi
$SSH "$TARGET" 'pidin -p auditlogd' > "$R/pidin.txt" 2>&1
$SCP "$TARGET:/data/sentinellog/audit.log" "$R/audit.log" 2>&1 | tee -a "$R/run.log"
# auditlogd runs detached (nohup, own stdout/stderr) so ssh does not hang; fetch its output for B.
$SCP "$TARGET:/tmp/auditlogd.out" "$R/auditlogd.out" 2>&1 | tee -a "$R/run.log"

echo "== host verification" | tee -a "$R/run.log"
# Compare the log's tail with the head auditlogd reported (STATUS above). verify.py would also pick
# the AUDITLOG_STATUS line up from run.log; passing it explicitly makes the check visible here.
EXPECT=()
[ -n "$STATUS" ] && EXPECT=(--expect-head "$STATUS")
python3 host/verify.py "$R/audit.log" ${EXPECT[@]+"${EXPECT[@]}"} --report "$R/report.html" 2>&1 | tee -a "$R/run.log"
