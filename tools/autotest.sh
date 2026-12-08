#!/bin/bash
# Runs one automated benchmark in the real game through Steam, then prints the result.
#
#   tools/autotest.sh [--set key=value]... [--scenario "..."] [--menu-after D] [--save-as NAME]
#                     <save file in "save games"> [days] [timeout seconds]
#
# WRAP="heaptrack -o /path/out" (environment): run the game under a wrapper such as heaptrack.
# --menu-after D: run D days, exit to the main menu and let the menu continue the same save, then run [days].
# --menu-cycles N: do that N times in the same process (the memory in use is logged at each exit).
# --save-as NAME: at the end, save as "save games/NAME.eu4" and quit once it is written.
# --args "...": extra arguments for the game, e.g. "-seed=12345" (the game's own fixed random seed, used whenever a
# game starts; with it two runs of the same save give the same game).
#
# --console "..." runs one console command when the run starts (e.g. --console "fixed_dice 1").
# --scenario runs a test scenario when the run starts (src/patches/AutotestScenario.cpp), e.g.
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
SAVE_AS=""
GAME_ARGS=()
while true; do
  case "${1:-}" in
    --set) SETS+=("$2"); shift 2 ;;
    --scenario) SCENARIO="$2"; shift 2 ;;
    --console) CONSOLE="$2"; shift 2 ;;
    --menu-after) MENU_AFTER="$2"; shift 2 ;;
    --menu-cycles) MENU_CYCLES="$2"; shift 2 ;;
    --save-as) SAVE_AS="$2"; shift 2 ;;
    --args) read -r -a GAME_ARGS <<< "$2"; shift 2 ;;
    *) break ;;
  esac
done
SAVE="${1:?usage: autotest.sh <save file> [days] [timeout]}"
DAYS="${2:-1095}"
TIMEOUT="${3:-900}"
U="$HOME/.local/share/Paradox Interactive/Europa Universalis IV"
GAME="${EU4_DIR:-$HOME/.local/share/Steam/steamapps/common/Europa Universalis IV}"
LIB="${EU4CP_LIB:-$(cd "$(dirname "$0")/.." && pwd)/build/libeu4cp.so}"  # EU4CP_LIB: test another build
[ -f "$LIB" ] || { echo "no $LIB: build first" >&2; exit 2; }
D="$U/eu4cp"
[ -f "$U/save games/$SAVE" ] || { echo "no save \"$U/save games/$SAVE\"" >&2; exit 2; }
if pgrep -x eu4 >/dev/null; then echo "EU4 is already running" >&2; exit 2; fi

BACKUP=""
if [ -f "$U/continue_game.json" ]; then
  BACKUP="$(mktemp)"
  cp "$U/continue_game.json" "$BACKUP"
fi
INI_BACKUP="$(mktemp)"
cp "$D/eu4cp.ini" "$INI_BACKUP"
restore() {
  if [ -n "$BACKUP" ]; then cp "$BACKUP" "$U/continue_game.json"; rm -f "$BACKUP"; fi
  cp "$INI_BACKUP" "$D/eu4cp.ini"; rm -f "$INI_BACKUP"
  rm -f "$D/autotest.ini"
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
[ -n "$MENU_CYCLES" ] && printf 'menu_cycles = %s\n' "$MENU_CYCLES" >> "$D/autotest.ini"
[ -n "$SAVE_AS" ] && printf 'save_as = %s\n' "$SAVE_AS" >> "$D/autotest.ini"
rm -f "$D/autotest_result.txt"
LOGLINE=$(wc -l < "$D/eu4cp.log" 2>/dev/null || echo 0)

(cd "$GAME" && SteamAppId=236850 SteamGameId=236850 LD_PRELOAD="$LIB" exec ${WRAP:-} ./eu4 -continuelastsave "${GAME_ARGS[@]}") \
  >/dev/null 2>&1 &
GAME_PID=$!
END=$((SECONDS + TIMEOUT + 120))
while kill -0 "$GAME_PID" 2>/dev/null; do
  [ $SECONDS -lt $END ] || { echo "EU4 still running after the timeout; stopping it" >&2; kill "$GAME_PID"; break; }
  sleep 2
done
STATUS=0
wait "$GAME_PID" || STATUS=$?
echo "== EU4 exit status: $STATUS$([ $STATUS -gt 128 ] && echo " (signal $((STATUS - 128)))")"

echo "== eu4cp.log of this run:"
tail -n +"$((LOGLINE + 1))" "$D/eu4cp.log" | grep -E 'session:|menu_no_restart|starting, pid|autotest:|== months|measure: save|ERROR|WARN| skipped|startup: main menu' || true
echo "== result:"
cat "$D/autotest_result.txt" 2>/dev/null || { echo "no result (the game did not reach the end of the test)"; exit 1; }
