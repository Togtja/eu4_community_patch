#!/bin/bash
# Tests install.sh against made-up home folders holding the real game binaries, with the packages in dist/
# (tools/release/package.sh). Starts no game and touches no real install; a few seconds.
#
#   tools/release/test_install.sh        needs the Steam Linux game (EU4_DIR) or GOG's (EU4_GOG_DIR)
set -uo pipefail
cd "$(dirname "$0")/../.." || exit
# shellcheck source=../test/lib/game.sh
. tools/test/lib/game.sh
game_copy steam 2>/dev/null; [ -f "$GAME_DIR/eu4" ] || game_copy gog
LINUX="$GAME_DIR"
W=$(mktemp -d "${TMPDIR:-/tmp}/eu4cp install.XXXX") && [ -d "$W" ] || exit 1 # with a space, as Steam's folder of the game has
trap 'rm -rf "${W:?}"' EXIT # ${W:?}: stops instead of deleting /home if W were ever empty
FAILED=0
ok() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; FAILED=1; fi; }
run() { HOME="$W/home" bash -s -- --from "$PWD/dist" "$@" < install.sh > "$W/out" 2>&1; }
list() { (cd "$1" && find . -printf '%p %y %l\n' | sort; find . -type f -exec sha256sum {} + | sort -k2); }
steam_home() { # makes home/ with a Steam library elsewhere, as players with a second disk have
  rm -rf "${W:?}/home" "${W:?}/disk"; mkdir -p "$W/home/.local/share/Steam/steamapps" "$W/home/.steam" "$W/disk/steamapps/common/Europa Universalis IV"
  ln -s ../.local/share/Steam "$W/home/.steam/steam" # the same Steam under two names: one game, not two
  printf '"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"%s"\n\t}\n}\n' "$W/disk" > "$W/home/.local/share/Steam/steamapps/libraryfolders.vdf"
  printf '"AppState"\n{\n\t"appid"\t\t"236850"\n\t"installdir"\t\t"Europa Universalis IV"\n}\n' > "$W/disk/steamapps/appmanifest_236850.acf"
  G="$W/disk/steamapps/common/Europa Universalis IV"
}

steam_home; cp --reflink=auto "$LINUX"/eu4 "$LINUX"/lib*.so* "$G/"; list "$G" > "$W/before"
run --status; ok "status before: not installed" 'grep -q "not installed" "$W/out"'
run; ok "installs into the one Steam game, without asking" 'grep -q "Done" "$W/out"'
ok "the game would load the patch" 'grep -q ", installed$" "$W/out"'
ok "no game file changed" 'list "$G" | grep -Fxq -f <(grep "^[0-9a-f]\{64\}" "$W/before") && [ "$(cd "$G" && sha256sum eu4 lib*.so* | sha256sum)" = "$(cd "$LINUX" && sha256sum eu4 lib*.so* | sha256sum)" ]'
list "$G" > "$W/once"; run; list "$G" > "$W/twice"; ok "installing again changes nothing" 'cmp -s "$W/once" "$W/twice"'
printf 'broken' > "$G/glibc-hwcaps/x86-64-v2/libeu4cp.so"
ok "the game still starts loading with a broken patch file" '(cd "$G" && LD_BIND_NOW=1 LD_TRACE_LOADED_OBJECTS=1 ./eu4 | grep -q "libpops_api_game.so => /")'
run --uninstall; list "$G" > "$W/after"; ok "uninstalling leaves the folder as it was" 'cmp -s "$W/before" "$W/after"'

printf 'x' >> "$G/eu4"; run; ok "an unknown game version is said" 'grep -q "not one the patch knows" "$W/out"'; run --uninstall
mkdir "$W/bad"; cp dist/* "$W/bad/"; printf 'x' >> "$W/bad/eu4cp-linux-x86_64.tar.gz"
HOME="$W/home" bash install.sh --from "$W/bad" > "$W/out" 2>&1; ok "a damaged download is refused" '[ $? != 0 ] || grep -q "damaged" "$W/out"'
ok "and installs nothing" '[ ! -e "$G/glibc-hwcaps" ]'

steam_home; R="$W/disk/steamapps/compatdata/236850/pfx"; mkdir -p "$R"; echo "MZ" > "$G/eu4.exe"
printf 'WINE REGISTRY Version 2\n\n[Software\\\\Wine\\\\AppDefaults\\\\eu4.exe\\\\DllOverrides] 1797944416\n#time=1dd92146419854a\n"d3d9"="native"\n\n[Volatile] 1\n"a"="b"\n' > "$R/user.reg"; cp "$R/user.reg" "$W/reg"
run; run; ok "Proton: version.dll and one registry line, also after two installs" '[ -f "$G/version.dll" ] && [ "$(grep -c "native,builtin" "$R/user.reg")" = 1 ]'
ok "Proton: in the right section" '[ "$(sed -n "/DllOverrides/,/^\[Vol/p" "$R/user.reg" | grep -c "native,builtin")" = 1 ]'
run --uninstall; ok "Proton: uninstalling restores the registry and the folder" 'cmp -s "$W/reg" "$R/user.reg" && [ "$(ls "$G")" = eu4.exe ]'
printf 'WINE REGISTRY Version 2\n' > "$R/user.reg"; run; ok "Proton: a prefix without the section gets it" 'tail -2 "$R/user.reg" | head -1 | grep -qF "[Software\\\\Wine\\\\AppDefaults\\\\eu4.exe\\\\DllOverrides]"'
run --uninstall; echo "another mod" > "$G/version.dll"; run; ok "another mod's version.dll is left alone" 'grep -q "another mod" "$G/version.dll" && [ ! -e "$G/eu4cp_version.txt" ]'
run --uninstall; ok "also when uninstalling" 'grep -q "another mod" "$G/version.dll"'

rm -rf "${W:?}/home"; mkdir "$W/home"; run; ok "no game: says how to name the folder" 'grep -q -- "--game" "$W/out"'
head -c 9000 install.sh | HOME="$W/home" bash > "$W/out" 2>&1; ok "a download cut off half way does nothing" '[ -z "$(ls -A "$W/home")" ]'
exit $FAILED
