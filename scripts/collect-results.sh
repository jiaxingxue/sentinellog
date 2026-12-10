#!/usr/bin/env bash
# Move results/current (+ build.log) into results/YYYY-MM-DD-wN so agents can read them.
# Usage: scripts/collect-results.sh [window-number]
set -u
D=$(date +%Y-%m-%d)
N="${1:-}"
if [ -z "$N" ]; then N=1; while [ -d "results/$D-w$N" ]; do N=$((N+1)); done; fi
DEST="results/$D-w$N"
mkdir -p "$DEST"
[ -d results/current ] && mv results/current/* "$DEST"/ 2>/dev/null && rmdir results/current
[ -f build.log ] && mv build.log "$DEST/build.log"
if [ ! -f "$DEST/notes.md" ]; then
  printf '# Window %s notes\n\n- What worked:\n- What failed:\n- Questions for agents:\n' "$DEST" > "$DEST/notes.md"
fi
echo "Results saved to $DEST - edit notes.md, then git add/commit/push."
