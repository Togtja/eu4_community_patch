#!/bin/bash
# update_test.sh for Windows: the companion mod brings version 0.2.0 to GOG's Windows test copy (lib/game.sh: win) with
# 0.1.0, whose version.dll is in use while it is replaced. The mod is taken out of the copy's user folder afterwards.
# About three minutes after the first build.
#
#   tools/test/headless.sh tools/test/update_win_test.sh
set -uo pipefail
cd "$(dirname "$0")/../.." || exit
. tools/test/lib/game.sh
game_copy win || exit 2
B="$HOME/personal/games/eu4cp_update_test_win.build" U="$GAME_USER" LOG="$GAME_USER/eu4cp/eu4cp.log"
if pgrep -x eu4.exe > /dev/null; then echo "the Windows EU4 is already running" >&2; exit 2; fi
for file in "$U/mod" "$U/dlc_load.json" "$U/eu4cp/companion_mod.txt"; do
  [ ! -e "$file" ] || { echo "$file exists: this test needs a user folder without mods" >&2; exit 2; }
done
T=$(mktemp -d) && [ -d "$T" ] || exit 1
cleanup() {
  mute_stop; wine_screen_stop
  rm -rf "${U:?}/mod" "${U:?}/dlc_load.json" "${U:?}/eu4cp/companion_mod.txt" "${U:?}/eu4cp/mod_cover" "${U:?}/eu4cp/autotest.ini" "${T:?}"
  rm -f "${GAME_DIR:?}/eu4cp_version.txt"; find "$GAME_DIR" -maxdepth 2 -name '*.eu4cp-*' -delete
  wine_install_dll "$REPO/build-win/version.dll"
}
trap cleanup EXIT
FAILED=0
ok() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1 (expected $2, got $3)"; FAILED=1; fi; }

for version in 0.1.0 0.2.0; do
  zip="$B/$version/eu4cp-windows-x86_64.zip"
  if [ ! -f "$zip" ] || [ -n "$(find src localisation gfx CMakeLists.txt -newer "$zip" -print -quit)" ]; then
    DIST="$B/$version" EU4CP_TEST_VERSION="$version" tools/release/package.sh windows > /dev/null || exit
  fi
  python3 -m zipfile -e "$zip" "$T/$version"
done
DIST="$B/0.2.0" tools/release/package_mod.sh "$T/mod" > /dev/null || exit
mkdir -p "$U/mod"; cp -R "$T/mod" "$U/mod/eu4cp"
{ cat "$T/mod/descriptor.mod"; echo 'path="mod/eu4cp"'; } > "$U/mod/eu4cp.mod"
echo '{"enabled_mods":["mod/eu4cp.mod"],"disabled_dlcs":[]}' > "$U/dlc_load.json"

hash() { sha256sum < "$1"; }
old() { find "$GAME_DIR" -maxdepth 2 -name '*.eu4cp-*' | wc -l; }
new() { tail -n +$((FROM + 1)) "$LOG" | tr -d '\r'; } # what the log got since FROM
until_log() { for _ in $(seq 1 "$2"); do [ "$(new | grep -c "$1")" = 0 ] || return 0; sleep 0.5; done; }
install_old() { wine_install_dll "$T/0.1.0/version.dll"; cp "$T/0.1.0/eu4cp_version.txt" "$GAME_DIR/"; FROM=$(wc -l < "$LOG"); }
ICON="wait 2; click mainmenu_panel_bottom/eu4cp_update_icon; wait 1" YES="click DefaultConfirm/AgreeButton" NO="click DefaultConfirm/DeclineButton"
ls -A "$GAME_DIR" > "$T/files"

# Restart later.
install_old
EU4CP_LIB="$T/0.1.0/version.dll" EU4CP_TEST_UPDATES=1 tools/test/autotest.sh --copy win --menu --ui "$ICON; $YES; wait 2; $NO; wait 1" 120 > "$T/run.out" 2>&1
ok "Yes installs the update" 0.2.0 "$(cat "$GAME_DIR/eu4cp_version.txt")"
ok "the DLL is the mod's" "$(hash "$T/0.2.0/version.dll")" "$(hash "$GAME_DIR/version.dll")"
ok "only the patch's files are new" "eu4cp_version.txt" "$(ls -A "$GAME_DIR" | grep -vxFf "$T/files" | grep -v '\.eu4cp-old$' | tr '\n' ' ' | sed 's/ $//')"

# Restart now: started without autotest.sh, which would stop the second game when the first one ends.
install_old
find "$GAME_DIR" -maxdepth 2 -name '*.eu4cp-*' -delete
printf 'days = 1\ntimeout = 120\nsave = (none)\nmenu_only = 1\nui = %s\n' "$ICON; $YES; wait 2; $YES; wait 30" > "$U/eu4cp/autotest.ini"
mute_start; wine_screen_start
EU4CP_TEST_UPDATES=1 wine_game -skiplauncher > /dev/null 2>&1 &
until_log "restarting the game" 240
until_log "Community Patch 0.2.0 (windows) starting" 120
ok "Restart now starts the new version" 1 "$(new | grep -c 'Community Patch 0.2.0 (windows) starting')"
until_log "added to the main menu$" 240
ok "with its patches" 2 "$(new | grep -c 'enabled patch(es) installed')"
ok "it has nothing more to tell" 1 "$(new | grep -c 'icon says version')"
ok "one game runs" 1 "$(pgrep -xc eu4.exe)"
ok "the replaced files are gone" 0 "$(old)"
[ $FAILED = 0 ] || { tail -5 "$T/run.out"; new | grep -E "update|starting|autotest|ERROR|WARN" | tail -20 | cut -c1-200; }
wine_kill; wait
exit $FAILED
