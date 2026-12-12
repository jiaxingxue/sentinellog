# Shared helpers for the Window 3 demo scenarios (sourced, not run). Host side, bash.
# Target: QNX 8.0 in QEMU with user-mode networking, sshd on localhost:2222
# (scripts/run-qemu-usernet.sh). Override with SL_TARGET=root@host and SL_SSH_PORT=22.
# (Not QNX_*: qnxsdp-env.sh sets QNX_TARGET to the SDK path, which broke the first W3 run.)
set -u
TARGET="${SL_TARGET:-root@localhost}"
PORT="${SL_SSH_PORT:-2222}"
SSH="ssh -p $PORT -o LogLevel=ERROR"
SCP="scp -P $PORT -o LogLevel=ERROR"
B=build/qnx

# scenario_init <name>: results go to results/current/<name>/ (collect-results.sh moves them).
# SL_RESULTS overrides results/current (the Linux e2e uses it so make test never touches real results).
scenario_init() {
  SCEN="$1"
  R="${SL_RESULTS:-results/current}/$SCEN"
  rm -rf "$R"; mkdir -p "$R"
  echo "== scenario $SCEN  (target $TARGET port $PORT, $(date -u +%Y-%m-%dT%H:%M:%SZ))" | tee "$R/run.log"
}

log() { echo "$*" | tee -a "$R/run.log"; }

# push: copy the QNX binaries and the target-side scenario scripts to /tmp on the target.
push() {
  for f in auditlogd watchdog sensor_sim cpu_hog; do
    [ -f "$B/$f" ] || { log "ERROR: $B/$f missing - run ./scripts/build-qnx.sh first"; exit 1; }
  done
  # Stop anything left from an earlier run first: a running /tmp/auditlogd cannot be overwritten,
  # and the scp failure would leave the OLD binary in place (first W3 run). slay: QNX 8.0 Utilities
  # Reference https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/s/slay.html
  $SSH "$TARGET" 'for p in sensor_sim watchdog cpu_hog auditlogd; do slay -f $p >/dev/null 2>&1; done; sleep 1; true' 2>&1 | tee -a "$R/run.log"
  if ! $SCP "$B/auditlogd" "$B/watchdog" "$B/sensor_sim" "$B/cpu_hog" qnx/demo/target/*.sh "$TARGET:/tmp/" >>"$R/run.log" 2>&1; then
    log "ERROR: copying binaries to the target failed - see $R/run.log"; exit 1
  fi
}

# on_target <cmd>: run a command on the target, output into run.log.
on_target() { $SSH "$TARGET" "$@" 2>&1 | tee -a "$R/run.log"; }

# fetch_and_verify <target dir>: record auditlogd's chain head as AUDITLOG_STATUS (after the last
# audit write), copy the run's files back, and verify the chain against that head.
fetch_and_verify() {
  local D="$1" STATUS f
  STATUS=$($SSH "$TARGET" 'cat /dev/auditlog' 2>&1 | grep -m1 'head=')
  if [ -n "$STATUS" ]; then log "AUDITLOG_STATUS $STATUS"; else log "WARNING: no status line from /dev/auditlog"; fi
  for f in audit.log metrics.csv watchdog.out sensor_sim.out cpu_hog.out auditlogd.out pidin.txt; do
    $SCP "$TARGET:$D/$f" "$R/$f" >/dev/null 2>&1 || true
  done
  log "== host verification"
  if [ -n "$STATUS" ]; then
    python3 host/verify.py "$R/audit.log" --expect-head "$STATUS" --report "$R/report.html" 2>&1 | tee -a "$R/run.log"
  else
    python3 host/verify.py "$R/audit.log" --report "$R/report.html" 2>&1 | tee -a "$R/run.log"
  fi
  return "${PIPESTATUS[0]}"
}

# check <description> <command...>: print PASS/FAIL for one expectation; FAIL is remembered.
FAILS=0
check() {
  local what="$1"; shift
  if "$@" >/dev/null 2>&1; then log "PASS: $what"; else log "FAIL: $what"; FAILS=$((FAILS+1)); fi
}
