#!/bin/bash
# Two-game multiplayer test on one computer: the GOG copy hosts, the Steam copy joins, both play the same days of a new
# game and each says whether anyone went out of sync.
#
#   tools/mp_test.sh [--set key=value]... [days] [timeout]
#
# Both games run with -nakamamp (Paradox's multiplayer service), the host also with -hardoos (the full out-of-sync
# check). Each game logs in with its own Paradox account: the GOG copy with the login kept in its profile (log in once
# by hand, in the GOG copy's multiplayer menu), the Steam copy with the Steam-linked one. Both drive their menus with
# the autotest's ui steps (src/patches/autotest/UiDriver.cpp):
#   host:  hosts "eu4cp mp <time>" with the password "eu4cp", picks a random nation, presses Play once the guest is
#          ready, runs the days at speed 5 and keeps unpausing until the guest is done (the game pauses everyone when
#          a player falls 25 days behind; with both games on one computer the guest does);
#   guest: finds that game in the server list, joins with the password, picks a random nation and presses Ready.
# --set applies to both games, for this run only.
set -uo pipefail
cd "$(dirname "$0")/.."

SETS=()
while [ "${1:-}" = "--set" ]; do SETS+=(--set "$2"); shift 2; done
DAYS="${1:-60}"
TIMEOUT="${2:-900}"
NAME="eu4cp mp $(date +%H%M%S)"
PASSWORD=eu4cp
SAVE=eu4cp_benchmark_1452.eu4 # not loaded (both start from the menu), but autotest.sh wants one
STEAM_LOG="$HOME/.local/share/Paradox Interactive/Europa Universalis IV/eu4cp/eu4cp.log"
GOG_LOG="$HOME/.local/share/Paradox Interactive/Europa Universalis IV GOG/eu4cp/eu4cp.log"
S=$(mktemp -d)

if pgrep -x eu4 >/dev/null; then echo "EU4 is already running" >&2; exit 2; fi

LOBBY=country_selection_panel/lobby/right
HOST_UI="online; click multi_player_button; wait 3; click host; wait 2; type host_window/edit $NAME; \
type host_window/password $PASSWORD; wait 1; click host_window/ok_host_button; wait 30; \
click $LOBBY/random_country_button; wait 2; click $LOBBY/play_button; wait 5; click startup_screen/close_button"
GUEST_UI="online; click multi_player_button; wait 3; click refresh_internet; select $NAME; wait 1; click join; wait 3; \
type connect_window/password $PASSWORD; click connect_window/ok_join_button; wait 8; \
click $LOBBY/random_country_button; wait 2; click $LOBBY/play_button; wait 10; click startup_screen/close_button"

START_LINE=$( (wc -l < "$GOG_LOG") 2>/dev/null || echo 0)
echo "== host: GOG copy, game \"$NAME\""
ALLOW_RUNNING=1 tools/autotest.sh "${SETS[@]}" --copy gog --role host --quit-when "$S/guest_done" --ui "$HOST_UI" \
  --args "-nakamamp -hardoos" "$SAVE" "$DAYS" "$TIMEOUT" > "$S/host.out" 2>&1 &
HOST=$!

# The guest starts once the host's game is up.
for _ in $(seq 1 180); do
  tail -n +"$((START_LINE + 1))" "$GOG_LOG" 2>/dev/null | grep -q 'CSession::Connect.*: ok' && break
  kill -0 $HOST 2>/dev/null || break
  sleep 1
done
echo "== guest: Steam copy"
ALLOW_RUNNING=1 tools/autotest.sh "${SETS[@]}" --copy steam --role guest --ui "$GUEST_UI" --args "-nakamamp" \
  "$SAVE" "$DAYS" "$TIMEOUT" > "$S/guest.out" 2>&1 &
GUEST=$!

wait $GUEST; touch "$S/guest_done"; wait $HOST
echo "== host result"; tail -2 "$S/host.out"
echo "== guest result"; tail -2 "$S/guest.out"
echo "(logs: $GOG_LOG and $STEAM_LOG)"
rm -rf "$S"
