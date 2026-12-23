#!/bin/bash
# Tests the join_settings patch: the GOG copy hosts a multiplayer game with other multiplayer.* switches than a second
# copy that joins. The second one must be told, take over the host's switches on Ok and then get in, without a restart.
# Needs what mp_test.sh needs: a Paradox login in each copy. About two minutes.
#
#   tools/test/headless.sh tools/test/join_test.sh [steam|win|steamwin] [host settings] [guest settings]
#   e.g. the host without the switches: tools/test/join_test.sh steam multiplayer=0 multiplayer=1
# SHOT=COMMAND is run while the dialog is open (for a screenshot).
set -uo pipefail
cd "$(dirname "$0")/../.." || exit
. tools/test/lib/game.sh
GUEST="${1:-steam}" HOST_SETS="${2:-multiplayer=1 multiplayer.monthly_skip_dead_tags=1}" GUEST_SETS="${3:-multiplayer=0}"
T="$HOME/personal/games/eu4cp_join_test" NAME="eu4cp join $(date +%H%M%S)"
[ ! -e "$T" ] || { echo "$T is there already: another run, or one that was stopped (then delete it)" >&2; exit 2; }
game_copy "$GUEST" || exit 2
mkdir -p "$T"
if [ -n "$GAME_WINE" ]; then U="$GAME_USER" USERDIR=(); else U="$T/user" USERDIR=(--userdir "$T/user"); mkdir -p "$U"; cp "$GAME_USER/settings.txt" "$U/"; fi
L="$U/eu4cp/eu4cp.log" FROM=$( (wc -l < "$U/eu4cp/eu4cp.log") 2> /dev/null || echo 0)
since() { tail -n +"$((FROM + 1))" "$L" 2> /dev/null; }
FAILED=0
ok() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1 (expected $2, got $3)"; FAILED=1; fi; }
until_log() { for _ in $(seq 1 "$1"); do since | grep -qE "$2" && return 0; sleep 0.5; done; return 1; } # half seconds, pattern

game_copy gog; HL="$GAME_USER/eu4cp/eu4cp.log" HFROM=$( (wc -l < "$GAME_USER/eu4cp/eu4cp.log") 2> /dev/null || echo 0); game_copy "$GUEST"
host_log() { tail -n +"$((HFROM + 1))" "$HL" 2> /dev/null; }
SETS=(); for kv in $HOST_SETS; do SETS+=(--set "$kv"); done
GSETS=(); for kv in $GUEST_SETS; do GSETS+=(--set "$kv"); done
tools/test/autotest.sh "${SETS[@]}" --copy gog --menu --args "-nakamamp" --ui "online; click multi_player_button; wait 3; click host; wait 2; \
type host_window/edit $NAME; type host_window/password eu4cp; wait 1; click host_window/ok_host_button; wait 2; file $T/hosting; file $T/done" 400 > "$T/host.out" 2>&1 &
HOST=$!
for _ in $(seq 1 240); do host_log | grep -q "done: click host_window/ok_host_button" && break; kill -0 $HOST 2> /dev/null || break; sleep 0.5; done
touch "$T/hosting"
HOST_CODE=$(host_log | grep -oE "settings code [0-9a-z]+-[0-9a-z]+" | tail -1 | sed 's/.*-//')

stop_guest() { if [ -n "$GAME_WINE" ]; then wine_kill; else pkill -x -f -- ".*eu4 .*-userdir=$U.*"; fi; sleep 2; }
JOIN="click join; wait 3; type connect_window/password eu4cp; click connect_window/ok_join_button; "
INI="$U/eu4cp/eu4cp.ini"; [ ! -f "$INI" ] || cp "$INI" "$T/before.ini"
ALLOW_RUNNING=1 tools/test/autotest.sh "${USERDIR[@]}" "${GSETS[@]}" --copy "$GUEST" --menu --args "-nakamamp" --ui "online; click multi_player_button; \
wait 3; click refresh_internet; select $NAME; wait 1; ${JOIN}wait 4; click DefaultConfirm/AgreeButton; wait 2; ${JOIN}wait 5; \
click country_selection_panel/lobby/right/random_country_button" 260 > "$T/guest.out" 2>&1 & # that button is there once it is in the host's lobby
G=$!
until_log 320 "join_settings: refused|autotest: (error|timeout)"; ok "the player is told why" 1 "$(since | grep -c 'join_settings: refused')"
if [ $FAILED = 0 ]; then
  sleep 1.5; [ -z "${SHOT:-}" ] || $SHOT
  until_log 180 "autotest: (ok|error|timeout)"
  ok "Ok takes over the host's settings" 1 "$(since | grep -c "the host's settings are taken over")"
  ok "the game joins with the host's switches" "$HOST_CODE" "$(since | grep -oE 'fingerprint \+eu4cp-[^ ]+' | tail -1 | sed 's/.*-//')"
  ok "and gets in" 1 "$(since | grep -c 'done: click country_selection_panel/lobby/right/random_country_button')"
  ok "without another word" 1 "$(since | grep -c 'join_settings: refused')"
  ok "or a restart" 1 "$(since | grep -c 'starting, pid')"
fi
stop_guest; touch "$T/done"; wait $G; wait
[ -z "${KEEP:-}" ] || cp "$L" "$KEEP"
if [ -f "$T/before.ini" ]; then cp "$T/before.ini" "$INI"; fi
[ $FAILED = 0 ] || { tail -n 4 "$T/host.out" "$T/guest.out"; since | grep -E "join_settings|settings code|session|ERROR|WARN|autotest" | tail -25 | cut -c1-200; }
rm -rf "${T:?}"
exit $FAILED
