#!/usr/bin/env bash
# Starts the Windows game under Wine with build-win/version.dll for SECONDS (default 90), then shows the start of
# this run's eu4cp log. Setup and screen: tools/wine_env.sh.
# Usage: tools/wine_test.sh [SECONDS]
set -euo pipefail
. "$(dirname "$0")/wine_env.sh"
. "$(dirname "$0")/mute.sh"
SECONDS_TO_RUN=${1:-90}
wine_install_dll "$(cd "$(dirname "$0")/.." && pwd)/build-win/version.dll"
LOG="$WIN_USER/eu4cp/eu4cp.log"
START=$( [ -f "$LOG" ] && wc -l < "$LOG" || echo 0)
wine_screen_start
mute_start
unload() {
    mute_stop
    wine_screen_stop
}
trap unload EXIT

cd "$WIN_GAME"
WINEDEBUG=-all timeout "$SECONDS_TO_RUN" wine eu4.exe -skiplauncher >/dev/null 2>&1 || true
wineserver -k 2>/dev/null || true
tail -n +"$((START + 1))" "$LOG" | grep -vE 'needs .* (which was not found|which is not known); skipped$' || true
