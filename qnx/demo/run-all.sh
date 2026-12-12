#!/usr/bin/env bash
# Window 3: run every demo scenario in order. Run from the repo root with QEMU running, after
# ./scripts/build-qnx.sh. Results: results/current/{cpu-hog,kill-logger,tamper}/  (about 2 minutes)
cd "$(dirname "$0")/../.." || exit 1
rc=0
for s in cpu-hog kill-logger tamper; do
  bash "qnx/demo/scenario-$s.sh" || rc=1
done
echo
echo "== summary"
grep -h '^PASS\|^FAIL\|^SKIP' results/current/*/run.log
echo "== run-all rc=$rc"
exit $rc
