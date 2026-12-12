#!/usr/bin/env bash
# Build SentinelLog for QNX 8.0 (x86_64 QEMU target). Run on Chris's laptop in WSL2/Ubuntu
# after: source ~/qnx800/qnxsdp-env.sh
set -u
OUT=build/qnx
mkdir -p "$OUT"
QCC="qcc -Vgcc_ntox86_64 -std=gnu99 -O2 -Wall"
CORE="core/sha256.c core/hashchain.c core/ewma.c"
rc=0

if ! command -v qcc >/dev/null 2>&1; then
  echo "ERROR: qcc not found. Run: source ~/qnx800/qnxsdp-env.sh"
  exit 1
fi

echo "== qcc version"; qcc -V 2>&1 | head -5

build() { echo "== build $1"; shift; if ! "$@"; then echo "BUILD FAILED: $*"; rc=1; fi; }

build test_core  $QCC -o $OUT/test_core  $CORE core/tests/test_core.c -lm
build chaincat   $QCC -o $OUT/chaincat   $CORE tools/chaincat.c -lm
build auditlogd  $QCC -o $OUT/auditlogd  $CORE qnx/auditlogd/al_store.c platform/plat_qnx.c qnx/auditlogd/auditlogd.c -lm -lslog2
# Apps (agent B). plat_qnx.c logs through slog2, so link libslog2 (Library Reference: slog2_register()).
build watchdog   $QCC -o $OUT/watchdog   core/ewma.c platform/plat_qnx.c apps/watchdog/watchdog.c -lm -lslog2
build sensor_sim $QCC -o $OUT/sensor_sim platform/plat_qnx.c apps/sensor_sim/sensor_sim.c -lm -lslog2
build cpu_hog    $QCC -o $OUT/cpu_hog    platform/plat_qnx.c apps/cpu_hog/cpu_hog.c -lm -lslog2

echo "== done (rc=$rc)"; ls -l $OUT
exit $rc
