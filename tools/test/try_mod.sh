#!/bin/bash
# For trying the companion mod by hand, in a sandbox: a copy of the Steam Linux game (it takes no extra space on btrfs)
# and a user folder of its own, so the real game, saves and playsets are not touched. The game opens as usual.
#
#   tools/test/try_mod.sh mod        1. only the companion mod: the main menu says the patch is not running
#   tools/test/try_mod.sh outdated   2. the mod with version 0.2.0 and the patch in version 0.1.0: the main menu's icon
#                                       changes; click it, Ok installs the update, and the game can restart into it
#   tools/test/try_mod.sh again      starts the sandbox as it was left
#   tools/test/try_mod.sh status     which version of the patch the sandbox has, and what its log says about the mod
#   tools/test/try_mod.sh clean      deletes the sandbox
#
# Updates from the mod are not signed yet, so the patch installs them only with EU4CP_TEST_UPDATES=1, which this sets.
# EU4CP_TRY_DIR: another place for the sandbox. EU4CP_TRY_NO_START=1: prepare it, but do not start the game.
set -euo pipefail
cd "$(dirname "$0")/../.."
. tools/test/lib/game.sh
SANDBOX="${EU4CP_TRY_DIR:-$HOME/personal/games/eu4cp_try}"
MARK="$SANDBOX/eu4cp-sandbox" # only a folder with this file is ever emptied
OLD=0.1.0 NEW=0.2.0
game_copy "${EU4CP_TRY_COPY:-steam}"
# Your own settings (the volume, the language) are only read.
REAL="$GAME_DIR" REAL_USER="$GAME_USER"
[ "$GAME_USERDIR" = "" ] || REAL_USER="${XDG_DATA_HOME:-$HOME/.local/share}/Paradox Interactive/Europa Universalis IV"

remove() {
  [ -e "$SANDBOX" ] || return 0
  [ -f "$MARK" ] || { echo "$SANDBOX is not a sandbox of this script; it is left alone" >&2; exit 2; }
  rm -rf "${SANDBOX:?}"
}
fresh() { # the game as it is, and a user folder with your settings and only the companion mod in $1
  if pgrep -x -f -- ".*eu4 .*-userdir=$SANDBOX/user.*" > /dev/null; then echo "close the sandbox's game first" >&2; exit 2; fi
  remove
  mkdir -p "$SANDBOX/user/mod" && : > "$MARK"
  echo "Copying the game..."
  cp -R --reflink=auto "$REAL" "$SANDBOX/game"
  # A patch installed in the real game is not part of the test.
  rm -rf "${SANDBOX:?}/game/glibc-hwcaps"; if [ -L "$SANDBOX/game/x86_64" ]; then rm "$SANDBOX/game/x86_64"; fi
  cp "$REAL_USER/settings.txt" "$SANDBOX/user/" 2> /dev/null || printf 'language="l_english"\n' > "$SANDBOX/user/settings.txt"
  cp -R "$1" "$SANDBOX/user/mod/eu4cp"
  { cat "$1/descriptor.mod"; echo "path=\"$SANDBOX/user/mod/eu4cp\""; } > "$SANDBOX/user/mod/eu4cp.mod"
  echo '{"enabled_mods":["mod/eu4cp.mod"],"disabled_dlcs":[]}' > "$SANDBOX/user/dlc_load.json"
}
packages() { # builds both versions if there are none newer than the sources
  local newest version
  for version in "$OLD" "$NEW"; do
    newest="$SANDBOX.build/$version/eu4cp-linux-x86_64.tar.gz"
    if [ ! -f "$newest" ] || [ -n "$(find src localisation gfx mod CMakeLists.txt -newer "$newest" -print -quit)" ]; then
      echo "Building version $version..."
      DIST="$SANDBOX.build/$version" EU4CP_TEST_VERSION="$version" tools/release/package.sh linux > /dev/null
    fi
  done
  rm -rf "${SANDBOX:?}.build/mod"
  DIST="$SANDBOX.build/$NEW" tools/release/package_mod.sh "$SANDBOX.build/mod" > /dev/null
}
start() {
  [ -z "${EU4CP_TRY_NO_START:-}" ] || return 0
  [ -f "$MARK" ] || { echo "no sandbox yet: start with \"mod\" or \"outdated\"" >&2; exit 2; }
  echo "Starting the game..."
  cd "$SANDBOX/game"
  exec env -u LD_PRELOAD "${GAME_ENV[@]}" EU4CP_TEST_UPDATES=1 ./eu4 -skiplauncher "-userdir=$SANDBOX/user" > "$SANDBOX/output.txt" 2>&1
}
installed() { HOME="$SANDBOX" bash install.sh --status --game "$SANDBOX/game" | sed "s#^$SANDBOX/game#The sandbox's patch#"; }

case "${1:-}" in
  mod) fresh mod; installed; start ;;
  outdated)
    packages
    fresh "$SANDBOX.build/mod"
    HOME="$SANDBOX" bash install.sh --install --game "$SANDBOX/game" --from "$SANDBOX.build/$OLD" > /dev/null
    installed; start ;;
  again) start ;;
  status)
    installed
    grep -hE "Community Patch mod|not running|is out|update" "$SANDBOX/user/eu4cp/eu4cp.log" 2> /dev/null | tail -12 || true ;;
  clean) remove; rm -rf "${SANDBOX:?}.build"; echo "The sandbox is gone." ;;
  *) sed -n '2,15p' "$0" | sed 's/^# \{0,1\}//'; exit 2 ;;
esac
