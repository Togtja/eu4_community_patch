#!/bin/bash
# To try this repository's build by hand: the GOG Linux game with the patch, nothing automatic, sound on. It plays in a
# user folder of its own (kept between runs), so its settings and saves are apart from the tests' and from your own.
#
#   tools/test/play.sh [mod folder]...
#
# For example with Anbennar: tools/test/play.sh ~/.local/share/Steam/steamapps/workshop/content/236850/1385440355
# EU4CP_PLAY_DIR: another place for the user folder.
set -euo pipefail
cd "$(dirname "$0")/../.."
. tools/test/lib/game.sh
game_copy gog
U="${EU4CP_PLAY_DIR:-$HOME/personal/games/eu4cp_play}"
if pgrep -x eu4 > /dev/null; then echo "EU4 is already running" >&2; exit 2; fi
mkdir -p "$U/mod"
# The first time with your own settings (resolution, volume) from Steam's game, which are only read.
MINE="$(dirname "$GAME_USER")/Europa Universalis IV/settings.txt"
[ -f "$U/settings.txt" ] || cp "$MINE" "$U/" 2> /dev/null || cp "$GAME_USER/settings.txt" "$U/" 2> /dev/null || true
rm -f "$U"/mod/play_*.mod
MODS=()
for folder in "$@"; do
  folder=$(realpath "$folder")
  name="mod/play_${#MODS[@]}.mod"
  { cat "$folder/descriptor.mod"; printf '\npath="%s"\n' "$folder"; } > "$U/$name"
  MODS+=("\"$name\"")
done
(IFS=,; echo "{\"enabled_mods\":[${MODS[*]}],\"disabled_dlcs\":[]}") > "$U/dlc_load.json"
echo "Starting the game. Its user folder: $U"
cd "$GAME_DIR"
exec env "${GAME_ENV[@]}" LD_PRELOAD="$GAME_LIB" ./eu4 "-userdir=$U" > "$U/output.txt" 2>&1
