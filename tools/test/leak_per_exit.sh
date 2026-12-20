#!/bin/bash
# Memory each exit to the menu keeps: runs <save> under heaptrack once with 1 exit to the menu and once with N, and
# prints the difference per extra exit, grouped by the game function that allocated it.
#   tools/test/leak_per_exit.sh <save> [N=4] [out dir]
# Needs heaptrack. Each run takes one to two minutes; the game window opens. COPY=gog (environment)
# uses that copy of the game instead of Steam's.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SAVE="$1"; N="${2:-4}"; OUT="${3:-${TMPDIR:-/tmp}/eu4cp_heap}"
mkdir -p "$OUT"
for c in 1 "$N"; do
  rm -f "$OUT/c$c.zst" "$OUT/c$c.leak.txt"
  WRAP="heaptrack --record-only -o $OUT/c$c" "$HERE/autotest.sh" --set menu_no_restart=1 --menu-after 5 \
    --menu-cycles "$c" "$SAVE" 5 1500 | grep -E '^ok|EU4 exit status' || true
  heaptrack_print -f "$OUT/c$c.zst" -p 0 -a 0 -T 0 -l 0 --flamegraph-cost-type leaked -F "$OUT/c$c.leak.txt" >/dev/null
done
python3 "$HERE/lib/leak_per_exit.py" "$OUT/c1.leak.txt" "$OUT/c$N.leak.txt" "$((N - 1))"
