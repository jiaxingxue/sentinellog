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
scp $SSH_OPTS $B/test_core $B/auditlogd $B/chaincat "$TARGET:/tmp/" 2>&1 | tee -a "$R/run.log"

ssh $SSH_OPTS "$TARGET" 'uname -a' > "$R/uname.txt" 2>&1
echo "== test_core on QNX" | tee -a "$R/run.log"
ssh $SSH_OPTS "$TARGET" '/tmp/test_core' 2>&1 | tee -a "$R/run.log"

echo "== auditlogd smoke test" | tee -a "$R/run.log"
ssh $SSH_OPTS "$TARGET" 'mkdir -p /data/sentinellog; rm -f /data/sentinellog/audit.log; /tmp/auditlogd -o /data/sentinellog/audit.log & sleep 1; ls -l /dev/auditlog; echo "watchdog|ALARM|alarm_id=1 value=9.8 z=5.2 latency_us=0" > /dev/auditlog; echo "watchdog|ALARM_CLEAR|alarm_id=1" > /dev/auditlog; cat /dev/auditlog' 2>&1 | tee -a "$R/run.log"
# Record the chain head that auditlogd itself reports (SPEC section 3 status line: "seq=<n> head=<hash>").
# verify.py --expect-head compares the log's tail against it, which catches tail truncation/rewrites.
echo "== auditlogd head (cat /dev/auditlog)" | tee -a "$R/run.log"
ssh $SSH_OPTS "$TARGET" 'cat /dev/auditlog' 2>&1 | tee "$R/head.txt" | tee -a "$R/run.log"
ssh $SSH_OPTS "$TARGET" 'pidin -p auditlogd' > "$R/pidin.txt" 2>&1
scp $SSH_OPTS "$TARGET:/data/sentinellog/audit.log" "$R/audit.log" 2>&1 | tee -a "$R/run.log"

echo "== host verification" | tee -a "$R/run.log"
EXPECT=()
if grep -q -- '--expect-head' host/verify.py && grep -q 'head=' "$R/head.txt" 2>/dev/null; then
  EXPECT=(--expect-head "$(grep -m1 'head=' "$R/head.txt")")
fi
python3 host/verify.py "$R/audit.log" "${EXPECT[@]}" --report "$R/report.html" 2>&1 | tee -a "$R/run.log"
