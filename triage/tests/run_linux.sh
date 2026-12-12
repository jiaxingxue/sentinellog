#!/usr/bin/env bash
# Optional advisory triage (docs/SPEC.md section 7) - Linux build + tests for TRIAGE=1 only.
# Dev stand-in, not submission evidence. Needs build/linux/{chaincat,sensor_sim} from `make all`.
#   1. golden test: C features/classes == triage/features.py + Python model on triage/golden.csv
#   2. e2e: sensor_sim replays data/triage_demo.csv (one event per fault class) -> watchdog -T -> triage
#      - the alarm lines (sample numbers, values, z) are identical with triage on and off
#      - one TRIAGE record per alarm, with the class the simulator injected, CONFIG triage=on model=<sha12>
#      - the chain verifies
# Usage: triage/tests/run_linux.sh [build_dir]     (CC and CFLAGS as in the Makefile)
set -eu
B="${1:-build/linux}"
CC="${CC:-gcc}"
CFLAGS="${CFLAGS:--std=c99 -O2 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L}"
SHA12=$(sha256sum triage/triage_model.h | cut -c1-12)
TF=(-DSL_TRIAGE "-DSL_TRIAGE_MODEL_SHA12=\"$SHA12\"")
OUT="$B/triage-e2e"
fail() { echo "TRIAGE FAIL: $*"; exit 1; }
count() { grep -c "\"type\":\"$1\"" "$2" || true; }

mkdir -p "$B"
$CC $CFLAGS "${TF[@]}" -o "$B/test_triage" triage/triage_feat.c triage/tests/test_triage.c -lm
$CC $CFLAGS "${TF[@]}" -pthread -o "$B/triage" apps/triage/triage.c triage/triage_feat.c platform/plat_posix.c -lm
$CC $CFLAGS "${TF[@]}" -pthread -o "$B/watchdog_triage" apps/watchdog/watchdog.c core/ewma.c platform/plat_posix.c -lm
"./$B/test_triage" triage/golden.csv

rm -rf "$OUT"; mkdir -p "$OUT"
CHAN="tri-$$"
FIFO="$OUT/auditlog.fifo"
run() {   # run <name> <watchdog binary> <extra watchdog args...>
  local name=$1 wd=$2; shift 2
  rm -f "$FIFO"; mkfifo "$FIFO"
  "$B/chaincat" < "$FIFO" > "$OUT/$name.audit.log" &
  local cat=$!
  "$wd" -c "$CHAN" -a "$FIFO" -A 0.05 -z 5.0 "$@" > "$OUT/$name.watchdog.out" 2> "$OUT/$name.watchdog.err" &
  local wdp=$!
  "$B/sensor_sim" -c "$CHAN" -p 1000 -r data/triage_demo.csv 2> "$OUT/$name.sensor_sim.err"
  wait $wdp || fail "$name: watchdog exited non-zero"
  wait $cat || fail "$name: chaincat exited non-zero"
}

# Triage off: the default watchdog binary (TRIAGE=0 build).
run off "$B/watchdog"
# Triage on: TRIAGE=1 watchdog with -T, triage process on its own channel name per run.
"$B/triage" -a "$FIFO" > "$OUT/triage.out" 2> "$OUT/triage.err" &
TRI=$!   # attaches "triage"; the FIFO is created by run() just below, triage opens it lazily
run on "$B/watchdog_triage" -T
wait $TRI || fail "triage exited non-zero"

# The alarm path is identical with triage on and off (SPEC 7.1): same alarms on the same samples.
cut -d' ' -f1-5 "$OUT/off.watchdog.out" > "$OUT/off.alarms"
cut -d' ' -f1-5 "$OUT/on.watchdog.out" > "$OUT/on.alarms"
cmp -s "$OUT/off.alarms" "$OUT/on.alarms" || { diff "$OUT/off.alarms" "$OUT/on.alarms"; fail "alarm lines differ with triage on"; }
NA=$(grep -c '^ALARM ' "$OUT/on.watchdog.out")
[ "$NA" -eq 4 ] || fail "expected 4 alarms from data/triage_demo.csv, got $NA"

python3 host/verify.py "$OUT/on.audit.log" > "$OUT/verify.txt" || { cat "$OUT/verify.txt"; fail "chain not intact"; }
grep -q "\"msg\":\"triage=on model=$SHA12\"" "$OUT/on.audit.log" || fail "no CONFIG triage=on model=$SHA12"
grep -q '"msg":"triage=off"' "$OUT/off.audit.log" || fail "no CONFIG triage=off in the triage-off run"
[ "$(count TRIAGE "$OUT/off.audit.log")" -eq 0 ] || fail "TRIAGE records with triage off"
[ "$(count TRIAGE "$OUT/on.audit.log")" -eq "$NA" ] || fail "expected one TRIAGE record per alarm"

# Each alarm's class matches the fault the simulator injected at that sample (truth column of the CSV).
i=0
for seq in $(grep '^ALARM ' "$OUT/on.watchdog.out" | sed 's/.* seq=\([0-9]*\) .*/\1/'); do
  i=$((i + 1))
  truth=$(sed -n "$((seq + 1))p" data/triage_demo.csv | cut -d, -f2)
  grep -q "\"type\":\"TRIAGE\",\"msg\":\"alarm_id=$i class=$truth conf=[01]\.[0-9][0-9] model=$SHA12 triage_us=[0-9]*" \
    "$OUT/on.audit.log" || fail "alarm $i (sample $seq): expected class=$truth"
done
grep -h '"type":"TRIAGE"' "$OUT/on.audit.log" | sed 's/.*"msg":"\([^"]*\)".*/  \1/'
echo "triage e2e OK: $NA alarms, alarm lines identical with triage off and on, $NA TRIAGE records match the injected faults"
rm -f "$FIFO"
