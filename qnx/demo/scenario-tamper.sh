#!/usr/bin/env bash
# Window 3 demo scenario: tamper with a real QNX audit log and show verify.py catching it.
# Host only (no target needed). Uses results/current/kill-logger/audit.log, or the log given as $1.
# Results: results/current/tamper/
cd "$(dirname "$0")/../.." || exit 1
. qnx/demo/common.sh
SRC="${1:-results/current/kill-logger/audit.log}"
[ -f "$SRC" ] || { echo "ERROR: $SRC not found - run qnx/demo/scenario-kill-logger.sh first, or pass a log"; exit 1; }
scenario_init tamper
cp "$SRC" "$R/original.log"
STATUS=$(grep -h '^AUDITLOG_STATUS ' "$(dirname "$SRC")/run.log" 2>/dev/null | tail -1 | sed 's/^AUDITLOG_STATUS //')
log "source: $SRC  ${STATUS:+(auditlogd head: $STATUS)}"
ALARM=$(grep -m1 '"type":"ALARM"' "$R/original.log" | sed 's/^{"seq":\([0-9]*\),.*/\1/')
LAST=$(tail -1 "$R/original.log" | sed 's/^{"seq":\([0-9]*\),.*/\1/')
log "first ALARM record: seq=$ALARM, last record: seq=$LAST"

# expect_detected <name> <verify args...>: verify.py must exit 1 (problems found)
expect_detected() {
  local name="$1" rc; shift
  log "--- $name"
  python3 host/verify.py "$@" 2>&1 | tee -a "$R/run.log"; rc=${PIPESTATUS[0]}
  if [ "$rc" -eq 1 ]; then log "PASS: $name detected"; else log "FAIL: $name not detected (exit $rc)"; FAILS=$((FAILS+1)); fi
}

check "original log verifies INTACT" python3 host/verify.py "$R/original.log"
python3 tools/tamper.py edit "$R/original.log" -o "$R/edit.log" --seq "$ALARM" --set value=4.10
expect_detected "edit: hide the alarm (value lowered)" "$R/edit.log" --report "$R/edit.html"
python3 tools/tamper.py edit "$R/original.log" -o "$R/edit-rehash.log" --seq "$ALARM" --msg "all fine" --rehash
expect_detected "edit + rehash (smarter attacker)" "$R/edit-rehash.log"
python3 tools/tamper.py delete "$R/original.log" -o "$R/delete.log" --seq "$ALARM"
expect_detected "delete the alarm record" "$R/delete.log"
python3 tools/tamper.py reorder "$R/original.log" -o "$R/reorder.log" --seq "$ALARM" --with $((ALARM+1))
expect_detected "reorder two records" "$R/reorder.log"
if [ -n "$STATUS" ]; then
  head -n -1 "$R/original.log" > "$R/truncate.log"
  expect_detected "truncate the newest record (needs auditlogd's head)" "$R/truncate.log" --expect-head "$STATUS"
else
  log "SKIP: truncation check (no AUDITLOG_STATUS for this log)"
fi
log "== tamper: $FAILS check(s) failed"
exit $FAILS
