#!/bin/bash
# Tests that settings changed in the settings window act while the game runs (PatchDef::live). About three minutes.
#
#   tools/test/headless.sh tools/test/live_test.sh [gog|steam|win|steamwin] [save file in "save games"]
# PARTS="same play menu" (environment): only some of these three.
#
# same: The patches that do not change the game's results, switched off and on again in the middle of a running game:
#    its save must be the same, value by value, as that of a run nobody touched (same seed).
# play: The gameplay patches, switched on and off in a running game: they must do their work in between.
# menu: menu_no_restart, off at the start and switched on in the main menu: the exit of a game started after that stays
#    in the process.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit
. tools/test/lib/game.sh
COPY="${1:-gog}" SAVE="${2:-eu4cp_test_nodlc.eu4}" DAYS=240
export COPY
game_copy "$COPY" || exit 2
L="$GAME_USER/eu4cp/eu4cp.log" G="$GAME_USER/save games"
W=$(mktemp -d) && [ -d "$W" ] || exit 1
INI="$GAME_USER/eu4cp/eu4cp.ini"; [ ! -f "$INI" ] || cp "$INI" "$W/before.ini" # the window writes to it
trap 'rm -f "$G/eu4cp_live_plain.eu4" "$G/eu4cp_live_switched.eu4"; [ ! -f "$W/before.ini" ] || cp "$W/before.ini" "$INI"; rm -rf "${W:?}"' EXIT
PARTS=" ${PARTS:-same play menu} " RAN=()
FAILED=0
ok() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1 (expected $2, got $3)"; FAILED=1; fi; }
some() { if [ "$2" -gt 0 ]; then echo "ok   $1 ($2)"; else echo "FAIL $1"; FAILED=1; fi; }
run() { # name, autotest options
  RAN+=("$1")
  local from; from=$( (wc -l < "$L") 2> /dev/null || echo 0); tools/test/autotest.sh --copy "$COPY" "${@:2}" > "$W/$1.out" 2>&1
  tail -n +"$((from + 1))" "$L" | tr -d '\r' > "$W/$1.log"
}
count() { grep -cE "$2" "$W/$1.log"; }
# Settings codes (src/core/SettingsCode.h): the defaults; LOCAL below changed (fix_reset_leaks goes off only with menu_no_restart); PLAY below on; menu_no_restart off.
DEFAULTS=3gfzz1-2 CHANGED=3r3gw1-2 ALL_PLAY=3qzzz1-2 RESTART=3g7zz1-2
set_code() { echo "wait 1; type eu4cp_settings_dialog/eu4cp_code_settings $1; wait 0.5; click eu4cp_settings_dialog/AgreeButton; "; }
ROW="click menu_panel/eu4cp_settings_row; " IN_GAME="click menu_button; wait 1; click menu_panel/eu4cp_settings_row; "
MENU="click mainmenu_panel_bottom/eu4cp_settings_button; "
dump() { python3 tools/test/lib/eu4bin_dump.py "$G/eu4cp_live_$1.eu4" | grep -vE '^/#(337f|3382) = ' > "$W/$1.txt"; }

LOCAL=(speed5_frame_interval modifiers_fast save_compress save_numbers fix_subject_modifier_leak fix_reset_leaks menu_no_restart measure join_settings)
if [[ $PARTS == *" same "* ]]; then
run plain --args "-seed=12345" --save-as eu4cp_live_plain "$SAVE" $DAYS 200
run switched --set menu_no_restart=1 --args "-seed=12345" --save-as eu4cp_live_switched --ui "wait 1; $IN_GAME$(set_code $CHANGED)wait 6; $ROW$(set_code $DEFAULTS)wait 1" "$SAVE" $DAYS 200
for k in "${LOCAL[@]}"; do ok "$k switched twice while the game ran" "now off now on" "$(grep -oE "patch $k: now (on|off)" "$W/switched.log" | sed 's/.*: //' | sort | tr '\n' ' ' | sed 's/ $//')"; done
some "months measured while measure was on" "$(count switched 'measure: month')"
if dump plain && dump switched && [ -s "$W/plain.txt" ]; then
  ok "the same game as without switching ($(wc -l < "$W/plain.txt") values, lines that differ)" 0 "$(diff "$W/plain.txt" "$W/switched.txt" | grep -c '^[<>]')"
else ok "both games saved" yes no; fi
fi

PLAY=(diplomacy_change_monthly monthly_skip_dead_tags estates_monthly_validity tradition_refresh)
if [[ $PARTS == *" play "* ]]; then
run gameplay --ui "wait 1; $IN_GAME$(set_code $ALL_PLAY)wait 8; $ROW$(set_code $DEFAULTS)wait 1" "$SAVE" $DAYS 200
for k in "${PLAY[@]}"; do some "$k did its work in between" "$(grep -E "$k: [0-9]+ " "$W/gameplay.log" | grep -vcE ", 0 skipped|: 0 full")"; done
fi

if [[ $PARTS == *" menu "* ]]; then
run menu --set menu_no_restart=0 --menu --ui "$MENU$(set_code $DEFAULTS)wait 1; ${NEW_GAME:-click single_player_button; wait 3; \
click country_selection_panel/lobby/right/random_country_button; wait 2; click country_selection_panel/lobby/right/play_button; wait 2; \
click start_game_dialog/start_button; wait 5; click startup_screen/close_button}; wait 1; click menu_button; wait 1; click menu_panel/menu_resign_button; \
wait 1; click DefaultDialog/AgreeButton; wait 2; click endgame_dialog/quit_button; wait 3; $MENU$(set_code $RESTART)wait 1" 200
ok "menu_no_restart switched on in the menu: the exit stays in the process" 1 "$(count menu 'back in the main menu without a restart')"
ok "and switched off after it" "now on now off" "$(grep -oE "patch menu_no_restart: now (on|off)" "$W/menu.log" | sed 's/.*: //' | tr '\n' ' ' | sed 's/ $//')"
fi
for r in "${RAN[@]}"; do ok "$r: no error" 0 "$(count $r ' ERROR ')"; ok "$r: the run ended well" 1 "$(count $r 'autotest: ok')"; done
[ -z "${KEEP:-}" ] || cp "$W"/*.log "$W"/*.out "$KEEP"/
exit $FAILED
