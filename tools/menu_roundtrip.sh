#!/bin/bash
# Checks menu_no_restart: is a game continued after an in-process "exit to menu" the same as a fresh one?
#
#   tools/menu_roundtrip.sh <save file in "save games"> [days] [seed]
#
# Runs the save twice with the game's own fixed random seed (-seed=N): once in a fresh process, once after running
# 2 days, exiting to the main menu in the same process and continuing the same save. Both are saved after [days]
# and compared value by value (tools/eu4bin_dump.py), ignoring the save's id and campaign_length (real time played).
# Needs the same as tools/autotest.sh; the two test saves are deleted afterwards.
set -euo pipefail
SAVE="${1:?usage: menu_roundtrip.sh <save file> [days] [seed]}"
DAYS="${2:-30}"
SEED="${3:-12345}"
HERE="$(cd "$(dirname "$0")" && pwd)"
G="$HOME/.local/share/Paradox Interactive/Europa Universalis IV/save games"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"; rm -f "$G/eu4cp_roundtrip_fresh.eu4" "$G/eu4cp_roundtrip_menu.eu4"' EXIT

"$HERE/autotest.sh" --args "-seed=$SEED" --save-as eu4cp_roundtrip_fresh "$SAVE" "$DAYS" 600 | tail -1
"$HERE/autotest.sh" --set menu_no_restart=1 --args "-seed=$SEED" --menu-after 2 --save-as eu4cp_roundtrip_menu \
  "$SAVE" "$DAYS" 900 | tail -1
for k in fresh menu; do
  python3 "$HERE/eu4bin_dump.py" "$G/eu4cp_roundtrip_$k.eu4" | grep -vE '^/#(337f|3382) = ' > "$TMP/$k.txt"
done
if diff -q "$TMP/fresh.txt" "$TMP/menu.txt" >/dev/null; then
  echo "same: the game continued after the in-process exit matches the fresh one after $DAYS days"
else
  echo "DIFFERENT: $(diff "$TMP/fresh.txt" "$TMP/menu.txt" | grep -c '^[<>]') lines; first:"
  diff "$TMP/fresh.txt" "$TMP/menu.txt" | head -20
  exit 1
fi
