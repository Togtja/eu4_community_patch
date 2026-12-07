#!/bin/sh
# Loads libeu4cp.so into the real game binary under gdb and stops at main(): the patch's load-time work has run,
# the game itself has not (no window, no Steam needed). Prints the tail of eu4cp.log, then any gdb commands given
# as arguments, e.g.:
#   tools/check_in_game.sh 'x/5fw &gGameSpeedRenderInterval' 'x/2i 0x13d91ca'
#   EU4CP_SELFTEST=modifiers tools/check_in_game.sh
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
lib=${EU4CP_LIB:-$here/build/libeu4cp.so}
game=${EU4CP_GAME_DIR:-$HOME/.local/share/Steam/steamapps/common/Europa Universalis IV}
log="${XDG_DATA_HOME:-$HOME/.local/share}/Paradox Interactive/Europa Universalis IV/eu4cp/eu4cp.log"

# Turn each argument into "-ex <command>", after the setup commands.
for cmd in "$@"; do set -- "$@" -ex "$cmd"; shift; done
# EU4CP_SELFTEST (e.g. "modifiers") is passed on to the game process: patches run their self-tests at load.
set -- -ex 'set confirm off' -ex 'set debuginfod enabled off' -ex "set environment LD_PRELOAD=$lib" \
  -ex "set environment EU4CP_SELFTEST=${EU4CP_SELFTEST:-}" -ex 'break main' -ex run "$@"
cd "$game"
lines_before=$( [ -f "$log" ] && wc -l < "$log" || echo 0)
LD_LIBRARY_PATH="$game" timeout 120 gdb -q -batch "$@" -ex kill ./eu4 2>&1 |
  grep -vE '^\[|Thread |libthread|debuginfod|^$' || true
echo "--- eu4cp.log (this run)"
tail -n +"$((lines_before + 1))" "$log"
