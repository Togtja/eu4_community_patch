#!/bin/bash
# Two-game multiplayer test on one computer: the GOG copy hosts, the Steam copy joins (--host-copy, --guest-copy: the GOG
# Windows game under Wine on either side), both play the same days of a new game and each says whether anyone went out
# of sync.
#
#   tools/test/mp_test.sh [--host-copy gog|win] [--guest-copy steam|gog|win|steamwin] [--set key=value]... [days] [timeout]
#   e.g. Windows host, Linux guest: tools/test/mp_test.sh --host-copy win --guest-copy gog 40
#
# Both games run with -nakamamp (Paradox's multiplayer service), the host also with -hardoos (the full out-of-sync
# check). Each game logs in with its own Paradox account: the GOG copy with the login kept in its profile (log in once
# by hand, in the GOG copy's multiplayer menu), the Steam copy with the Steam-linked one. Both drive their menus with
# the autotest's ui steps (src/patches/autotest/UiDriver.cpp):
#   host:  hosts "eu4cp mp <time>" with the password "eu4cp", picks a random nation, presses Play once the guest is
#          ready and Start in the in-game lobby (without that Start the games are not in step, and the game's own
#          out-of-sync check stays off: CIngameLobby::GameStarted), runs the days at speed 5 and keeps unpausing until
#          the guest is done (the game pauses everyone when a player falls 25 days behind; with both games on one
#          computer the guest does);
#   guest: finds that game in the server list, joins with the password, picks a random nation and presses Ready.
# Each game writes the game state's sync checksums after every day's tick; at the end this script compares them and
# says "in sync" (exit 0) or "OUT OF SYNC from day …" (exit 1). --set applies to both games, for this run only.
# --desync makes the guest change one value of its own game after 10 days (tools/test/autotest.sh --desync-after): the
# run must then end with "oos", which shows the check works.
# --guest-copy win or --host-copy win: the GOG Windows game plays that side. It logs in with the Paradox account kept in
# its own profile (log in once by hand in its multiplayer menu, with another account than the other side's).
# --guest-copy steamwin: Steam's Windows game, logged in through the running Steam client.
# --guest-userdir DIR gives the Steam copy a user folder of its own: needed when the usual one has mods switched on (the
# GOG copy has none, so the versions differ), and the test then stays away from the saves there. A settings.txt with
# language="l_english" in it avoids the question at the first start.
set -uo pipefail
cd "$(dirname "$0")/../.."
. tools/test/lib/game.sh

SETS=()
GUEST_EXTRA=()
HOST_EXTRA=()
while :; do
  case "${1:-}" in
    --set) SETS+=(--set "$2"); shift 2 ;;
    --desync) GUEST_EXTRA+=(--desync-after 10); shift ;; # the guest leaves the host's game state after 10 days
    --guest-userdir) GUEST_USERDIR="$2"; shift 2 ;;        # the Steam guest's user folder (default: its usual one)
    --guest-copy) GUEST_COPY="$2"; shift 2 ;;              # steam (default), gog, win or steamwin
    --host-copy) HOST_COPY="$2"; shift 2 ;;                # gog (default) or win
    --host-set) HOST_EXTRA+=(--set "$2"); shift 2 ;;   # a setting for one side only, e.g. to test the handshake
    --guest-set) GUEST_EXTRA+=(--set "$2"); shift 2 ;;
    --save-as) HOST_EXTRA+=(--save-as "$2-host"); GUEST_EXTRA+=(--save-as "$2-guest"); shift 2 ;; # both save at the end
    *) break ;;
  esac
done
DAYS="${1:-60}"
TIMEOUT="${2:-900}"
NAME="eu4cp mp $(date +%H%M%S)"
PASSWORD=eu4cp
SAVE=none  # both start from the menu; autotest.sh wants a name in its place
GUEST_COPY="${GUEST_COPY:-steam}"
game_copy "$GUEST_COPY" || exit 2
GUEST_LOG="${GUEST_USERDIR:-$GAME_USER}/eu4cp/eu4cp.log"
[ -n "${GUEST_USERDIR:-}" ] && GUEST_EXTRA+=(--userdir "$GUEST_USERDIR")
HOST_COPY="${HOST_COPY:-gog}"
[ "$HOST_COPY" != "$GUEST_COPY" ] || { echo "the host and the guest must be different copies" >&2; exit 2; }
game_copy "$HOST_COPY" || exit 2
HOST_LOG="$GAME_USER/eu4cp/eu4cp.log"
S=$(mktemp -d)
HS="$S"; [ -z "$GAME_WINE" ] || HS="Z:$S"  # the folder as the host sees it (Wine: Z: is /)

# The desktop holds back a window behind another one, and with vsync the game waits for it: a day took over a minute.
export vblank_mode=0 __GL_SYNC_TO_VBLANK=0

if pgrep -x eu4 >/dev/null; then echo "EU4 is already running" >&2; exit 2; fi

LOBBY=country_selection_panel/lobby/right
HOST_UI="online; click multi_player_button; wait 3; click host; wait 2; type host_window/edit $NAME; \
type host_window/password $PASSWORD; wait 1; click host_window/ok_host_button; file $HS/guest_ready; wait 2; \
click $LOBBY/random_country_button; wait 2; click $LOBBY/play_button; \
file $HS/guest_loaded; wait 3; click ingame_lobby_window/start_button; wait 3; click startup_screen/close_button"
GUEST_UI="online; click multi_player_button; wait 3; click refresh_internet; select $NAME; wait 1; click join; wait 3; \
type connect_window/password $PASSWORD; click connect_window/ok_join_button; wait 8; \
click $LOBBY/random_country_button; wait 2; click $LOBBY/play_button; wait 10; click startup_screen/close_button"

rm -f "${HOST_LOG%/*}/autotest_sync.txt" "${GUEST_LOG%/*}/autotest_sync.txt"  # of an earlier run
START_LINE=$( (wc -l < "$HOST_LOG") 2>/dev/null || echo 0)
echo "== host: $HOST_COPY copy, game \"$NAME\""
ALLOW_RUNNING=1 tools/test/autotest.sh "${SETS[@]}" --copy "$HOST_COPY" --role host --quit-when "$HS/guest_done" ${HOST_EXTRA[@]+"${HOST_EXTRA[@]}"} --ui "$HOST_UI" \
  --args "-nakamamp -hardoos" "$SAVE" "$DAYS" "$TIMEOUT" > "$S/host.out" 2>&1 &
HOST=$!

# The guest starts once the host's game is up.
for _ in $(seq 1 180); do
  tail -n +"$((START_LINE + 1))" "$HOST_LOG" 2>/dev/null | grep -q 'CSession::Connect.*: ok' && break
  kill -0 $HOST 2>/dev/null || break
  sleep 1
done
echo "== guest: $GUEST_COPY copy"
GUEST_START=$( (wc -l < "$GUEST_LOG") 2>/dev/null || echo 0)
ALLOW_RUNNING=1 tools/test/autotest.sh "${SETS[@]}" "${GUEST_EXTRA[@]}" --copy "$GUEST_COPY" --role guest --ui "$GUEST_UI" --args "-nakamamp -hardoos" \
  "$SAVE" "$DAYS" "$TIMEOUT" > "$S/guest.out" 2>&1 &
GUEST=$!

# The host presses Play once the guest has pressed Ready, and Start once the guest is in the game: a game that starts
# to run before the guest has loaded is out of step from its first day. A guest that ends early also ends the waiting.
guest_did() {  # waits until the guest has done the step $1, then makes the file $2 the host waits for
  while kill -0 $GUEST 2>/dev/null; do
    grep -q "done: click $1" < <(tail -n +"$((GUEST_START + 1))" "$GUEST_LOG" 2>/dev/null) && break
    sleep 1
  done
  touch "$S/$2"
}
guest_did "$LOBBY/play_button" guest_ready
guest_did startup_screen/close_button guest_loaded
wait $GUEST; touch "$S/guest_done"; wait $HOST
echo "== host result"; tail -2 "$S/host.out"
echo "== guest result"; tail -2 "$S/guest.out"

# Both games wrote "date v0 … v139" after each day's tick (dates in game hours); the days both ran must match.
HOST_SYNC="$(dirname "$HOST_LOG")/autotest_sync.txt"
GUEST_SYNC="$(dirname "$GUEST_LOG")/autotest_sync.txt"
STATUS=0
if [ -s "$HOST_SYNC" ] && [ -s "$GUEST_SYNC" ]; then
  # "date v0 … v139" lines: the same date must have the same values; FIRST is the first date that differs
  read -r SAME FIRST < <(awk 'NR == FNR { d = $1; $1 = ""; host[d] = $0; next }
    ($1 in host) { d = $1; $1 = ""; if (host[d] == $0) same++; else if (first == "" || d < first) first = d }
    END { print same + 0, (first == "" ? "-" : first) }' "$HOST_SYNC" "$GUEST_SYNC")
  if [ "$FIRST" = "-" ]; then
    echo "== in sync: $SAME days with the same checksums in both games"
  else
    echo "== OUT OF SYNC from $(( FIRST / 8760 - 5000 )), day $(( FIRST / 24 % 365 + 1 )) of the year; $SAME days the same"
    STATUS=1
  fi
else
  echo "== no checksums to compare (a game did not write autotest_sync.txt)"
  STATUS=2
fi
echo "(logs: $HOST_LOG and $GUEST_LOG)"
rm -rf "$S"
exit $STATUS
