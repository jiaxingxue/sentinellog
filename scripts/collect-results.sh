#!/usr/bin/env bash
# Move results/current (+ build.log) into a new results/ folder so agents can read them.
# Usage: scripts/collect-results.sh [label]
#   default name: results/YYYY-MM-DD-HHMM-<branch>   e.g. results/2026-12-13-1711-main
#   with a label: results/YYYY-MM-DD-<label>          e.g. results/2026-12-13-w5
# The time and branch make names unique: a check for existing folders alone is not
# enough, because results/ from other branches are not in the working tree (the
# 2026-12-12 triage run reused "w1"). If the name exists anyway, -2, -3 ... is appended.
set -u
D=$(date +%Y-%m-%d)
if [ -n "${1:-}" ]; then
  NAME="$D-$1"
else
  BR=$(git symbolic-ref --short -q HEAD 2>/dev/null || git rev-parse --short HEAD 2>/dev/null || echo nogit)
  BR=${BR#claude/}
  BR=$(printf '%s' "$BR" | tr -c 'A-Za-z0-9._-' '-')
  NAME="$D-$(date +%H%M)-$BR"
fi
DEST="results/$NAME"
N=2
while [ -e "$DEST" ]; do DEST="results/$NAME-$N"; N=$((N+1)); done
mkdir -p "$DEST"
[ -d results/current ] && mv results/current/* "$DEST"/ 2>/dev/null && rmdir results/current
[ -f build.log ] && mv build.log "$DEST/build.log"
if [ ! -f "$DEST/notes.md" ]; then
  printf '# Window %s notes\n\n- What worked:\n- What failed:\n- Questions for agents:\n' "$DEST" > "$DEST/notes.md"
fi
echo "Results saved to $DEST - edit notes.md, then git add/commit/push."
