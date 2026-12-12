#!/usr/bin/env bash
# Linux end-to-end check (dev stand-in only, not submission evidence):
#   sensor_sim -> plat_chan -> watchdog -> audit device -> chaincat (core/) -> audit.log -> host/verify.py
# The audit device is a FIFO read by chaincat: like /dev/auditlog, one write() is one event, and an
# O_NONBLOCK open fails while no reader is attached, which exercises the AUDIT_GAP path.
# Usage: apps/tests/e2e_linux.sh [build_dir]   (writes into <build_dir>/e2e/)
set -eu
B="${1:-build/linux}"
OUT="$B/e2e"
rm -rf "$OUT"; mkdir -p "$OUT"
CHAN="e2e-$$"
FIFO="$OUT/auditlog.fifo"
fail() { echo "E2E FAIL: $*"; exit 1; }
count() { grep -c "\"type\":\"$1\"" "$2" || true; }

# ---- Scenario 1: auditlogd stand-in up the whole time; one injected excursion; demo settings ----
mkfifo "$FIFO"
"$B/chaincat" < "$FIFO" > "$OUT/audit.log" &
CAT=$!
"$B/watchdog" -c "$CHAN" -a "$FIFO" -m "$OUT/metrics.csv" -A 0.05 -z 5.0 > "$OUT/watchdog.out" 2> "$OUT/watchdog.err" &
WD=$!
"$B/sensor_sim" -c "$CHAN" -n 1500 -p 1000 -s 7 -F 800:40:2.0 2> "$OUT/sensor_sim.err"
wait $WD || fail "watchdog exited non-zero"
wait $CAT || fail "chaincat exited non-zero"
python3 host/verify.py "$OUT/audit.log" > "$OUT/verify.txt" || { cat "$OUT/verify.txt"; fail "scenario 1: chain not intact"; }
[ "$(count ALARM "$OUT/audit.log")" -ge 1 ]          || fail "scenario 1: no ALARM record"
grep -q '^ALARM alarm_id=[0-9]* seq=800 ' "$OUT/watchdog.out" || fail "scenario 1: injected fault at sample 800 not alarmed in the same sample"
[ "$(count ALARM_CLEAR "$OUT/audit.log")" -ge 1 ]    || fail "scenario 1: no ALARM_CLEAR record"
[ "$(count SAMPLE_SUMMARY "$OUT/audit.log")" -eq 15 ] || fail "scenario 1: expected 15 SAMPLE_SUMMARY records"
[ "$(count AUDIT_GAP "$OUT/audit.log")" -eq 0 ]      || fail "scenario 1: unexpected AUDIT_GAP"
grep -q '"msg":"triage=off"' "$OUT/audit.log"        || fail "scenario 1: no CONFIG triage=off record"
grep -q '"type":"CONFIG","msg":"ewma_alpha=0.05 z_thresh=5.0 ' "$OUT/audit.log" || fail "scenario 1: CONFIG does not record the demo settings"
grep -q ',alarm_latency_us,' "$OUT/metrics.csv"      || fail "scenario 1: no alarm_latency_us metric"
echo "e2e scenario 1 OK: $(wc -l < "$OUT/audit.log") records, $(count ALARM "$OUT/audit.log") alarm(s), chain INTACT"

# ---- Scenario 2: auditlogd stand-in starts late; alarms still fire and the gap is recorded ----
rm -f "$FIFO"; mkfifo "$FIFO"
"$B/watchdog" -c "$CHAN" -a "$FIFO" > "$OUT/watchdog2.out" 2> "$OUT/watchdog2.err" &
WD=$!
"$B/sensor_sim" -c "$CHAN" -n 1500 -p 1000 -s 7 -F 200:40:2.0 2> "$OUT/sensor_sim2.err" &
SS=$!
sleep 0.5
"$B/chaincat" < "$FIFO" > "$OUT/audit2.log" &
CAT=$!
wait $SS || fail "sensor_sim exited non-zero"
wait $WD || fail "watchdog exited non-zero"
wait $CAT || fail "chaincat exited non-zero"
grep -q '^ALARM alarm_id=1 seq=200 ' "$OUT/watchdog2.out" || fail "scenario 2: alarm did not fire while the audit log was down"
python3 host/verify.py "$OUT/audit2.log" > "$OUT/verify2.txt" || { cat "$OUT/verify2.txt"; fail "scenario 2: chain not intact"; }
grep -q '"type":"AUDIT_GAP","msg":"dropped=[1-9][0-9]* reason=auditlogd_unavailable"' "$OUT/audit2.log" \
                                                     || fail "scenario 2: no AUDIT_GAP record"
echo "e2e scenario 2 OK: alarm fired with the audit log down; $(grep -o 'dropped=[0-9]*' "$OUT/audit2.log" | head -1) recorded as AUDIT_GAP"

# ---- Demo tamper scenario (qnx/demo/scenario-tamper.sh) against scenario 1's log ----
python3 -c "import json,sys; r=json.loads(open(sys.argv[1]).read().split(chr(10))[-2]); print('AUDITLOG_STATUS seq=%d head=%s' % (r['seq'], r['hash']))" "$OUT/audit.log" > "$OUT/tsrc.run.log"
mkdir -p "$OUT/tsrc"; cp "$OUT/audit.log" "$OUT/tsrc/audit.log"; mv "$OUT/tsrc.run.log" "$OUT/tsrc/run.log"
TAMPER_OUT=$(bash qnx/demo/scenario-tamper.sh "$OUT/tsrc/audit.log" 2>&1) || { echo "$TAMPER_OUT"; fail "demo tamper scenario: a tampering was not detected"; }
mv results/current/tamper "$OUT/tamper" && rmdir results/current 2>/dev/null || true
echo "e2e demo tamper OK: $(echo "$TAMPER_OUT" | grep -c '^PASS') checks passed (edit, rehash, delete, reorder, truncate)"

# ---- Scenario 4: replayed CSV with a dead sensor (NaN): counted as invalid= in SAMPLE_SUMMARY ----
python3 -c "import random; random.seed(1); print('t,value'); [print('%d,%s' % (i, 'nan' if 120 <= i < 130 else '%.3f' % random.gauss(4, 0.1))) for i in range(200)]" > "$OUT/replay.csv"
rm -f "$FIFO"; mkfifo "$FIFO"
"$B/chaincat" < "$FIFO" > "$OUT/audit4.log" &
CAT=$!
"$B/watchdog" -c "$CHAN" -a "$FIFO" > "$OUT/watchdog4.out" 2> "$OUT/watchdog4.err" &
WD=$!
"$B/sensor_sim" -c "$CHAN" -p 1000 -r "$OUT/replay.csv" 2> "$OUT/sensor_sim4.err"
wait $WD || fail "scenario 4: watchdog exited non-zero"
wait $CAT || fail "scenario 4: chaincat exited non-zero"
grep -q 'invalid=10' "$OUT/audit4.log"             || fail "scenario 4: NaN samples not reported as invalid=10"
! grep -q 'nan' "$OUT/audit4.log"                   || fail "scenario 4: nan printed in the audit log"
python3 host/verify.py "$OUT/audit4.log" > /dev/null || fail "scenario 4: chain not intact"
echo "e2e scenario 4 OK: 10 NaN samples reported as invalid=10, no nan in the log"

# ---- Scenario 3: auditlogd stand-in hung (reader attached but never reads; blocking writes) ----
# -b opens the FIFO without O_NONBLOCK and -S 1 floods it, so the audit writer blocks once the pipe
# buffer is full. The console ALARM must still appear, and the watchdog must still exit.
rm -f "$FIFO"; mkfifo "$FIFO"
sleep 30 < "$FIFO" &
HUNG=$!
"$B/watchdog" -c "$CHAN" -a "$FIFO" -b -S 1 > "$OUT/watchdog3.out" 2> "$OUT/watchdog3.err" &
WD=$!
"$B/sensor_sim" -c "$CHAN" -n 1500 -p 1000 -s 7 -F 800:40:2.0 2> "$OUT/sensor_sim3.err"
wait $WD || fail "scenario 3: watchdog exited non-zero"
kill $HUNG 2>/dev/null || true; wait $HUNG 2>/dev/null || true
grep -q '^ALARM alarm_id=[0-9]* seq=800 ' "$OUT/watchdog3.out" || fail "scenario 3: alarm not shown while the audit device was hung"
grep -q 'audit device blocked' "$OUT/watchdog3.err"  || fail "scenario 3: audit writer was never blocked (test did not exercise a hang)"
echo "e2e scenario 3 OK: alarm shown on time with the audit device hung"
rm -f "$FIFO"
