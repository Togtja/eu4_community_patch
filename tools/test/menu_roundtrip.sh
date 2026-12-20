#!/bin/bash
# Checks menu_no_restart: is a game continued after an in-process "exit to menu" the same as a fresh one?
#
#   tools/test/menu_roundtrip.sh <save file in "save games"> [days] [seed]
#
# Runs the save twice with the game's own fixed random seed (-seed=N): once in a fresh process, once after running
# 2 days, exiting to the main menu in the same process and continuing the same save. Both are saved after [days]
# and compared value by value (lib/eu4bin_dump.py), ignoring the save's id and campaign_length (real time played).
# Needs the same as tools/test/autotest.sh; COPY=gog (environment) uses that copy of the game instead of
# Steam's. The two test saves are deleted afterwards.
#
# CONSOLE="cmd1 args; cmd2 args" runs console commands at the start of the first game of the exit-to-menu run only:
# "same" then means nothing those commands did outlives the return to the menu. ROUNDTRIP_CACHE=<dir> keeps the
# fresh run's dump there and reuses it for the same save, days and seed. EXITS=N exits to the menu N times (each after
# 2 days) before the compared run of the exit-to-menu side. SEARCH=1 starts both as the launcher does (autotest.sh
# --search-continue): the game then finds the save to continue by date, at start-up and at the return. The timeouts
# grow with [days], for multi-year runs.
#
# Single player is not reproducible over long runs when thread timing changes, even unpatched (2026-12-08: the 1452
# benchmark save, 3 years, all patches off: identical 4 of 4 times, but different with all CPU cores busy). So a
# multi-year "DIFFERENT" means something only on a save that is reproducible that long (the 1720 benchmark save is);
# check with two fresh runs first.
set -euo pipefail
SAVE="${1:?usage: menu_roundtrip.sh <save file> [days] [seed]}"
DAYS="${2:-30}"
SEED="${3:-12345}"
HERE="$(cd "$(dirname "$0")" && pwd)"
export COPY="${COPY:-steam}"
. "$HERE/lib/game.sh"
game_copy "$COPY"
G="$GAME_USER/save games"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"; rm -f "$G/eu4cp_roundtrip_fresh.eu4" "$G/eu4cp_roundtrip_menu.eu4"' EXIT

dump() { python3 "$HERE/lib/eu4bin_dump.py" "$G/eu4cp_roundtrip_$1.eu4" | grep -vE '^/#(337f|3382) = ' > "$TMP/$1.txt"; }
CACHED="${ROUNDTRIP_CACHE:+$ROUNDTRIP_CACHE/fresh_${SAVE%.eu4}_${DAYS}_${SEED}${SEARCH:+_search}.txt}"
if [ -n "$CACHED" ] && [ -s "$CACHED" ]; then
  cp "$CACHED" "$TMP/fresh.txt"
else
  "$HERE/autotest.sh" ${SEARCH:+--search-continue} --args "-seed=$SEED" --save-as eu4cp_roundtrip_fresh "$SAVE" "$DAYS" "$((600 + DAYS))" | tail -1
  dump fresh
  [ -n "$CACHED" ] && mkdir -p "$ROUNDTRIP_CACHE" && cp "$TMP/fresh.txt" "$CACHED"
fi
CONSOLE_ARGS=()
[ -n "${CONSOLE:-}" ] && CONSOLE_ARGS=(--console "$CONSOLE")
"$HERE/autotest.sh" ${SEARCH:+--search-continue} --set menu_no_restart=1 --args "-seed=$SEED" --menu-after 2 --menu-cycles "${EXITS:-1}" \
  --save-as eu4cp_roundtrip_menu \
  "${CONSOLE_ARGS[@]}" "$SAVE" "$DAYS" "$((900 + DAYS))" | tail -1
dump menu
if diff -q "$TMP/fresh.txt" "$TMP/menu.txt" >/dev/null; then
  echo "same: the game continued after the in-process exit matches the fresh one after $DAYS days"
else
  echo "DIFFERENT: $(diff "$TMP/fresh.txt" "$TMP/menu.txt" | grep -c '^[<>]') lines; first:"
  diff "$TMP/fresh.txt" "$TMP/menu.txt" | head -20
  exit 1
fi
