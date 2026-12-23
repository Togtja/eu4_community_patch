#!/bin/bash
# Runs one automated benchmark in the real game through Steam, then prints the result.
#
#   tools/test/autotest.sh [--set key=value]... [--scenario "..."] [--menu-after D] [--save-as NAME]
#                     <save file in "save games"> [days] [timeout seconds]
#
# WRAP="heaptrack -o /path/out" (environment): run the game under a wrapper such as heaptrack.
# --copy steam|gog|win|steamwin: which copy of the game to start (default steam, or COPY in the environment); win is
# the GOG Windows game under Wine, steamwin Steam's (it needs a Steam client: see lib/game.sh). Their folders and the
# setup for Wine: lib/game.sh.
# --userdir DIR: use DIR as the game's user folder (saves, settings, eu4cp/), passed on as -userdir=DIR.
# Steam's Linux copy has a test profile by default (lib/game.sh, GAME_USERDIR).
# --menu-after D: run D days, exit to the main menu and let the menu continue the same save, then run [days].
# --menu-cycles N: do that N times in the same process (the memory in use is logged at each exit).
# --menu-stay: after the last of those exits stay in the main menu and run the --ui steps there (no days after it).
# --save-as NAME: at the end, save as "save games/NAME.eu4" and quit once it is written.
# --args "...": extra arguments for the game, e.g. "-seed=12345" (the game's own fixed random seed, used whenever a
# game starts; with it two runs of the same save give the same game).
#
# --console "..." runs one console command when the run starts (e.g. --console "fixed_dice 1").
# --ui "step; step" drives the game's menus (src/patches/autotest/UiDriver.cpp), e.g. to host or join a multiplayer
# game; --role host|guest marks a multiplayer run (a guest never sets the speed; the save is not used). Without --role
# or --menu the save is continued at once, so the steps run in that game.
# --new-game: a new game through the menus (a random nation). UI_BEFORE="steps" (environment) runs steps before those.
# --menu: no game, only the --ui steps in the main menu; "ok" once they are done. Arguments: [timeout] only, e.g.
#   tools/test/autotest.sh --copy win --menu --ui "click mainmenu_panel_bottom/eu4cp_settings_button; wait 2" 120
# --desync-after D: after D days this game changes one value the others do not (France's prestige): a multiplayer
# test must then report the out of sync.
# --search-continue: start as the launcher does, without -continuelastsave, so the game finds the save to continue by
# date (the newest save); the save is made the newest first.
# --new-game: no save; starts a new 1444 game as a random country through the menus (Linux copies). With --save-as it
# makes a test save that has only the copy's own DLCs, e.g. for --copy win (--ironman: an ironman game, whose saves are
# binary; a normal game's autosaves are text):
#   tools/test/autotest.sh --copy gog --new-game --save-as eu4cp_test_nodlc 30
# --quit-when FILE keeps the game running after the result until FILE exists (a host waiting for its guest).
# --scenario runs a test scenario when the run starts (src/patches/autotest/AutotestScenario.cpp), e.g.
# --scenario "SHL DAN SWE FRA ENG". Extra environment (e.g. GLIBC_TUNABLES) is passed on to the game.
#
# --set changes one eu4cp.ini setting for this run only (as written in the file, e.g. --set
# monthly_skip_dead_tags=0 or --set save_numbers.verify=1); the file is put back afterwards.
#
# Steam must be running (the game checks ownership through it) and EU4 must not be. The script points
# continue_game.json at the save, asks the patch for an autotest (eu4cp/autotest.ini), starts the game binary
# directly with this build's libeu4cp.so and -continuelastsave (Steam's own start goes through the Paradox launcher,
# which waits for a click), waits for it to quit, and puts continue_game.json back. Settings come from eu4cp.ini.
set -euo pipefail
SETS=()
SCENARIO=""
CONSOLE=""
MENU_AFTER=""
MENU_CYCLES=""
MENU_STAY=""
SAVE_AS=""
UI=""
ROLE=""
QUIT_WHEN=""
NEW_GAME=""
GAME_ARGS=()
while true; do
  case "${1:-}" in
    --set) SETS+=("$2"); shift 2 ;;
    --copy) COPY="$2"; shift 2 ;;
    --userdir) USERDIR="$2"; shift 2 ;;
    --scenario) SCENARIO="$2"; shift 2 ;;
    --console) CONSOLE="$2"; shift 2 ;;
    --menu-after) MENU_AFTER="$2"; shift 2 ;;
    --menu-cycles) MENU_CYCLES="$2"; shift 2 ;;
    --menu-stay) MENU_STAY=1; shift ;;
    --save-as) SAVE_AS="$2"; shift 2 ;;
    --ui) UI="$2"; shift 2 ;;
    --role) ROLE="$2"; shift 2 ;;
    --quit-when) QUIT_WHEN="$2"; shift 2 ;;
    --new-game) NEW_GAME=1; shift ;;
    --menu) MENU=1; shift ;;
    --ironman) IRONMAN=1; shift ;;
    --search-continue) SEARCH_CONTINUE=1; shift ;;
    --desync-after) DESYNC_AFTER="$2"; shift 2 ;;
    --args) read -r -a GAME_ARGS <<< "$2"; shift 2 ;;
    *) break ;;
  esac
done
if [ -n "${NEW_GAME:-}" ]; then
  LOBBY=country_selection_panel/lobby/right
  UI="${UI_BEFORE:+$UI_BEFORE; }click single_player_button; wait 3; click $LOBBY/random_country_button; wait 2; click $LOBBY/play_button; wait 2; ${IRONMAN:+click start_game_dialog/ironman_checkbox; wait 1; }click start_game_dialog/start_button; \
${IRONMAN:+wait 2; type IronmanSaveSelectDialog/game_name ${SAVE_AS:-eu4cp_test_ironman}; wait 1; \
click IronmanSaveSelectDialog/save; }wait 5; click startup_screen/close_button"
  set -- "new game" "$@"
fi
[ -z "${MENU:-}" ] || set -- "(none)" 0 "$@"  # --menu: [timeout] only
SAVE="${1:?usage: autotest.sh <save file> [days] [timeout]}"
DAYS="${2:-1095}"
TIMEOUT="${3:-900}"
COPY="${COPY:-steam}"
. "$(dirname "$0")/lib/game.sh"
game_copy "$COPY"
U="$GAME_USER" USERDIR="${USERDIR:-$GAME_USERDIR}"
if [ -n "${USERDIR:-}" ]; then U="$USERDIR"; GAME_ARGS+=("-userdir=$USERDIR"); fi
D="$U/eu4cp"
[ -n "$NEW_GAME$ROLE${MENU:-}" ] || [ -f "$U/save games/$SAVE" ] || { echo "no save \"$U/save games/$SAVE\"" >&2; exit 2; }
if [ -n "$GAME_WINE" ]; then
  pgrep -x eu4.exe >/dev/null && { echo "the Windows EU4 is already running" >&2; exit 2; }
elif [ -z "${ALLOW_RUNNING:-}" ] && pgrep -x eu4 >/dev/null; then echo "EU4 is already running" >&2; exit 2; fi
mkdir -p "$D"
INI_EXISTED=1
[ -f "$D/eu4cp.ini" ] || { INI_EXISTED=""; : > "$D/eu4cp.ini"; }  # a first run here: the patch fills in its defaults

BACKUP=""
if [ -f "$U/continue_game.json" ]; then
  BACKUP="$(mktemp)"
  cp "$U/continue_game.json" "$BACKUP"
fi
INI_BACKUP="$(mktemp)"
cp "$D/eu4cp.ini" "$INI_BACKUP"
mute_start
restore() {
  mute_stop
  [ -n "$GAME_WINE" ] && wine_screen_stop
  if [ -n "$BACKUP" ]; then cp "$BACKUP" "$U/continue_game.json"; rm -f "$BACKUP"; fi
  # Without a file before the run, remove the one made for it: the next start writes the defaults again.
  if [ -n "$INI_EXISTED" ]; then cp "$INI_BACKUP" "$D/eu4cp.ini"; else rm -f "$D/eu4cp.ini"; fi
  rm -f "$INI_BACKUP"
  rm -f "$D/autotest.ini" "${STARTED:-}"
}
trap restore EXIT

cat > "$U/continue_game.json" <<JSON
{
	"title":	"eu4cp autotest",
	"desc":	"",
	"date":	"",
	"filename":	"save games/$SAVE"
}
JSON
for kv in "${SETS[@]}"; do
  k="${kv%%=*}"; v="${kv#*=}"
  if grep -qE "^${k//./\\.} = " "$D/eu4cp.ini"; then
    sed -i -E "s|^${k//./\\.} = .*|$k = $v|" "$D/eu4cp.ini"
  else  # a setting this build has but the file doesn't yet: the patch also finds a key in another section
    echo "warning: $k is not in eu4cp.ini (a patch's options are named patch.option, e.g." \
      "modifiers_fast.cannon_verify); added for this run" >&2
    grep -qx '\[autotest_set\]' "$D/eu4cp.ini" || printf '\n[autotest_set]\n' >> "$D/eu4cp.ini"
    printf '%s = %s\n' "$k" "$v" >> "$D/eu4cp.ini"
  fi
  echo "for this run: $k = $v"
done
printf 'days = %s\ntimeout = %s\n' "$DAYS" "$TIMEOUT" > "$D/autotest.ini"
printf 'save = %s\n' "$SAVE" >> "$D/autotest.ini"
[ -n "$SCENARIO" ] && printf 'scenario = %s\n' "$SCENARIO" >> "$D/autotest.ini"
[ -n "$CONSOLE" ] && printf 'console = %s\n' "$CONSOLE" >> "$D/autotest.ini"
[ -n "$MENU_AFTER" ] && printf 'menu_after = %s\n' "$MENU_AFTER" >> "$D/autotest.ini"
[ -n "${DESYNC_AFTER:-}" ] && printf 'desync_after = %s\n' "$DESYNC_AFTER" >> "$D/autotest.ini"
[ -n "$MENU_CYCLES" ] && printf 'menu_cycles = %s\n' "$MENU_CYCLES" >> "$D/autotest.ini"
[ -n "$SAVE_AS" ] && printf 'save_as = %s\n' "$SAVE_AS" >> "$D/autotest.ini"
[ -n "$UI" ] && printf 'ui = %s\n' "$UI" >> "$D/autotest.ini"
[ -n "$ROLE" ] && printf 'role = %s\n' "$ROLE" >> "$D/autotest.ini"
[ -n "$QUIT_WHEN" ] && printf 'quit_when = %s\n' "$QUIT_WHEN" >> "$D/autotest.ini"
[ -n "$MENU_STAY" ] && printf 'menu_stay = 1\n' >> "$D/autotest.ini"
[ -n "${MENU:-}" ] && printf 'menu_only = 1\n' >> "$D/autotest.ini"
rm -f "$D/autotest_result.txt"
LOGLINE=$(wc -l < "$D/eu4cp.log" 2>/dev/null || echo 0)

START=(-continuelastsave)
[ -n "$ROLE$NEW_GAME${MENU:-}" ] && START=(-skiplauncher)
if [ -n "${SEARCH_CONTINUE:-}" ]; then
  # As a start from the launcher: no save named, so the game continues the newest save; this one is made the newest.
  START=(-skiplauncher)
  touch "$U/save games/$SAVE"
  printf 'search_continue = 1\n' >> "$D/autotest.ini"
fi  # a multiplayer run starts from the menu; others continue the save (ui steps too)
if [ -n "$GAME_WINE" ]; then
  wine_install_dll "$GAME_LIB"
  wine_screen_start
  wine_game "${START[@]}" "${GAME_ARGS[@]}" >/dev/null 2>&1 &
else
  (cd "$GAME_DIR" && exec env "${GAME_ENV[@]}" LD_PRELOAD="$GAME_LIB" ${WRAP:-} ./eu4 "${START[@]}" "${GAME_ARGS[@]}") \
    >/dev/null 2>&1 &
fi
GAME_PID=$!
STARTED="$(mktemp)"  # crash reports newer than this are this run's
END=$((SECONDS + TIMEOUT + 120))
stop_game() { if [ -n "$GAME_WINE" ]; then wine_kill; else kill "$GAME_PID"; fi; }
while kill -0 "$GAME_PID" 2>/dev/null; do
  [ $SECONDS -lt $END ] || { echo "EU4 still running after the timeout; stopping it" >&2; stop_game; break; }
  # The game crashed: its crash reporter waits for a click, so stop it (the report's stack trace goes in the output).
  CRASH=$(find "$U/crashes" -mindepth 1 -maxdepth 1 -type d -newer "$STARTED" 2>/dev/null | head -1 || true)
  if [ -n "$CRASH" ]; then
    echo "EU4 crashed ($CRASH); stopping it" >&2
    sed -n '/^Unhandled/p; /^Stack Trace/,/^$/p' "$CRASH/exception.txt" 2>/dev/null | head -14 >&2
    sleep 3; stop_game; break
  fi
  # The patch refused the request (written as an "error" result at start): nothing will end the game.
  if [ "$(head -1 "$D/autotest_result.txt" 2>/dev/null)" = error ]; then echo "the patch refused the test; stopping EU4" >&2; stop_game; break; fi
  sleep 2
done
STATUS=0
wait "$GAME_PID" || STATUS=$?
echo "== EU4 exit status: $STATUS$([ $STATUS -gt 128 ] && echo " (signal $((STATUS - 128)))")"

echo "== eu4cp.log of this run:"
tail -n +"$((LOGLINE + 1))" "$D/eu4cp.log" | grep -E 'session:|menu_no_restart|starting, pid|autotest:|== months|measure: save|ERROR|WARN| skipped|startup: main menu' || true
echo "== result:"
cat "$D/autotest_result.txt" 2>/dev/null || { echo "no result (the game did not reach the end of the test)"; exit 1; }
