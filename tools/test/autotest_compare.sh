#!/bin/bash
# A/B benchmark: alternates runs of two settings variants and prints each run and the means.
#
#   tools/test/autotest_compare.sh <save> <days> <runs> "<A --set options>" "<B --set options>"
#
# Example (gameplay patches off vs on, 3 runs each of 2 years):
#   tools/test/autotest_compare.sh eu4cp_benchmark_1452.eu4 730 3 \
#     "--set diplomacy_change_monthly=0 --set monthly_skip_dead_tags=0" \
#     "--set diplomacy_change_monthly=1 --set monthly_skip_dead_tags=1"
# COPY=gog or COPY=win (environment) uses another copy of the game than Steam's.
# Runs alternate A, B, A, B... so slow drift (heat, background load) hits both alike.
set -euo pipefail
SAVE="$1"; DAYS="$2"; RUNS="$3"; A="$4"; B="$5"
HERE="$(cd "$(dirname "$0")" && pwd)"
export COPY="${COPY:-steam}"
. "$HERE/lib/game.sh"
game_copy "$COPY"
D="$GAME_USER/eu4cp"
declare -a RA RB
for i in $(seq "$RUNS"); do
  for v in A B; do
    opts="$A"; [ $v = B ] && opts="$B"
    rm -f "$D/autotest_result.txt"  # a run that does not start must not count the one before again
    # shellcheck disable=SC2086
    "$HERE/autotest.sh" $opts "$SAVE" "$DAYS" $((DAYS / 5 + 300)) >/dev/null 2>&1 || true
    r=$(sed -n 2p "$D/autotest_result.txt" 2>/dev/null | grep -oE '= [0-9.]+ days/s' | grep -oE '[0-9.]+' || true)
    echo "run $i $v: ${r:-failed} days/s"
    [ -n "$r" ] && { [ $v = A ] && RA+=("$r") || RB+=("$r"); }
  done
done
mean() { printf '%s\n' "$@" | awk '{s+=$1; n++} END {if (n) printf "%.2f (%d runs)", s/n, n; else print "none"}'; }
echo "A: $(mean "${RA[@]}")   [$A]"
echo "B: $(mean "${RB[@]}")   [$B]"
