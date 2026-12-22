#!/bin/bash
# Runs the patches' self-tests in the real game, before its own code starts: each compares a patch with the game's own
# code. Fails if one reports a difference or does not report at all. All of them in one start of the game.
#
#   tools/test/selftest.sh [--copy steam|gog|win|steamwin] [modifiers|numbers|save|triggers|zip]...    (default: all five)
#   tools/test/selftest.sh [--copy ...] --load [gdb command]...    no tests: load the patch and print its log
#
# The Linux copies run under gdb and stop at main(): no window, no Steam. --load then also runs the gdb commands, e.g.
#   tools/test/selftest.sh --load 'x/5fw &gGameSpeedRenderInterval' 'x/2i 0x13d91ca'
# --copy win starts the GOG Windows game under Wine (setup: lib/game.sh) and stops it once the tests have reported, or
# after LIMIT seconds (environment, default 60); with --load always after LIMIT seconds. It opens a window, which
# tools/test/headless.sh hides. The tested patches must be on in eu4cp.ini (they are by default).
set -euo pipefail
. "$(dirname "$0")/lib/game.sh"
declare -A PATCH=([modifiers]=modifiers_fast [numbers]=save_numbers [save]=save_compress [triggers]=trigger_ranks
                  [zip]=zip_libdeflate)
COPY=${COPY:-steam} LOAD="" LIMIT=${LIMIT:-60}
while true; do
  case "${1:-}" in
    --copy) COPY="${2:-}"; shift 2 ;;
    --load) LOAD=1; shift ;;
    -*) sed -n '2,12s/^# \?//p' "$0" >&2; exit 2 ;;
    *) break ;;
  esac
done
game_copy "$COPY"
TESTS=()
if [ -z "$LOAD" ]; then
  TESTS=("$@")
  [ $# -gt 0 ] || TESTS=(modifiers numbers save triggers zip)
  for t in "${TESTS[@]}"; do
    [ -n "${PATCH[$t]:-}" ] || { echo "no self-test \"$t\"; there are: ${!PATCH[*]}" >&2; exit 2; }
  done
elif [ -n "$GAME_WINE" ] && [ $# -gt 0 ]; then
  echo "gdb commands work with the Linux copies only" >&2; exit 2
fi
export EU4CP_SELFTEST="${TESTS[*]}"

LOG="$GAME_USER/eu4cp/eu4cp.log"
START=$( [ -f "$LOG" ] && wc -l < "$LOG" || echo 0)
run_log() { [ ! -f "$LOG" ] || tail -n +"$((START + 1))" "$LOG" | tr -d '\r'; }  # this run's part of the log

run_linux() {
  local args=(-ex 'set confirm off' -ex 'set debuginfod enabled off' -ex "set environment LD_PRELOAD=$GAME_LIB"
              -ex 'break main' -ex run) cmd
  for cmd in "$@"; do args+=(-ex "$cmd"); done
  (cd "$GAME_DIR" && LD_LIBRARY_PATH="$GAME_DIR" timeout "$LIMIT" gdb -q -batch "${args[@]}" -ex kill ./eu4 2>&1) |
    grep -vE '^\[|Thread |libthread|debuginfod|^$' || true
}

finished() {  # has the Windows game logged every test's result?
  [ -z "$LOAD" ] || return 1
  local log t; log=$(run_log)
  for t in "${TESTS[@]}"; do
    grep -qE "(ERROR .*${PATCH[$t]}|INFO  ${PATCH[$t]} self-test: )" <<< "$log" || return 1
  done
}

run_windows() {
  if pgrep -x eu4.exe >/dev/null; then echo "the Windows EU4 is already running" >&2; exit 2; fi
  trap 'mute_stop; wine_screen_stop' EXIT
  wine_install_dll "$GAME_LIB"
  wine_screen_start
  mute_start
  (cd "$GAME_DIR" && WINEDEBUG=-all exec wine eu4.exe -skiplauncher) >/dev/null 2>&1 &
  local game=$! end=$((SECONDS + LIMIT))
  until finished; do
    kill -0 "$game" 2>/dev/null || { echo "the game ended by itself" >&2; break; }
    [ $SECONDS -lt $end ] || { [ -n "$LOAD" ] || echo "stopped after $LIMIT s" >&2; break; }
    sleep 0.5
  done
  sleep 1  # the rest of what it is logging
  wineserver -k 2>/dev/null || true
}

if [ -n "$LOAD" ]; then
  if [ -n "$GAME_WINE" ]; then run_windows; else run_linux "$@"; fi
  echo "--- eu4cp.log (this run)"
  run_log
  exit 0
fi
if [ -n "$GAME_WINE" ]; then run_windows; else run_linux >/dev/null; fi
OUT=$(run_log)
FAILED=0
for t in "${TESTS[@]}"; do
  p=${PATCH[$t]}
  if grep -q "ERROR .*$p" <<< "$OUT"; then
    echo "FAIL $p:"; grep -m5 "ERROR .*$p" <<< "$OUT"; FAILED=1
  elif ! grep -q "INFO  $p self-test: " <<< "$OUT"; then
    echo "FAIL $p: no self-test result in the log"; FAILED=1
  else
    echo "ok   $(grep -m1 "INFO  $p self-test: " <<< "$OUT" | sed 's/.*INFO  //' | cut -c1-110)"
  fi
done
exit $FAILED
