#!/bin/bash
# Tests the companion mod (mod/) in the game: the icon about a newer version, that disabling the mod switches the patch
# off, and that an ironman game goes on with the mod enabled (with a save eu4cp_test_iron_nodlc.eu4: autotest.sh). Every case has a user folder of its own, so no real one is touched; about two minutes.
#
#   tools/test/headless.sh tools/test/mod_test.sh [gog|steam]    (default: gog)
set -uo pipefail
cd "$(dirname "$0")/../.." || exit
. tools/test/lib/game.sh
COPY="${1:-gog}"
game_copy "$COPY" || exit 2
[ -z "$GAME_WINE" ] || { echo "Linux copies only" >&2; exit 2; }
W=$(mktemp -d) && [ -d "$W" ] || exit 1
trap 'mute_stop; rm -rf "${W:?}"' EXIT
FAILED=0
ok() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1 (expected $2, got $3)"; FAILED=1; fi; }

prepare() { # case, enabled|disabled, seen before (yes|no), newest version (default 9.9.9)
  local u="$W/$1"
  mkdir -p "$u/mod" "$u/eu4cp"
  cp "$GAME_USER/settings.txt" "$u/" # the language, else the game asks for it
  cp -R mod "$u/mod/eu4cp"
  echo "version = ${4:-9.9.9}" > "$u/mod/eu4cp/eu4cp/release.txt"
  { cat mod/descriptor.mod; echo "path=\"$u/mod/eu4cp\""; } > "$u/mod/eu4cp.mod"
  printf '{"enabled_mods":[%s],"disabled_dlcs":[]}' "$([ "$2" = enabled ] && echo '"mod/eu4cp.mod"')" > "$u/dlc_load.json"
  [ "$3" = no ] || printf 'mod = mod/eu4cp.mod\n' > "$u/eu4cp/companion_mod.txt"
}
play() { # case, ui steps, autotest options
  local u="$W/$1" steps="$2"; shift 2
  ALLOW_RUNNING=1 PATH="$W/bin:$PATH" tools/test/autotest.sh --copy "$COPY" --userdir "$u" --menu --ui "$steps" "$@" 100 > "$u.out" 2>&1
}
lines() { grep -cE "$2" "$W/$1/eu4cp/eu4cp.log"; }

# A web browser that only notes the address.
mkdir "$W/bin"; printf '#!/bin/sh\necho "$1" >> "%s/opened"\n' "$W" > "$W/bin/xdg-open"; chmod +x "$W/bin/xdg-open"

prepare new enabled no             # a newer version
prepare current enabled yes 0.0.1  # none
prepare off disabled yes          # enabled once, now disabled
prepare ignored disabled yes      # the same with follow_mod = 0

play new "wait 2; click mainmenu_panel_bottom/eu4cp_update_icon; wait 1; click DefaultConfirm/AgreeButton; wait 1" # one game at a time: three need more memory than a laptop has
play current "click mainmenu_panel_bottom/eu4cp_menu_icon; wait 1; click eu4cp_settings_dialog/DeclineButton; wait 1"
play ignored "wait 1" --set follow_mod=0
mute_start # the patch is off in this one, and the autotest with it: start it directly
(cd "$GAME_DIR" && exec env "${GAME_ENV[@]}" LD_PRELOAD="$GAME_LIB" ./eu4 -skiplauncher "-userdir=$W/off") > /dev/null 2>&1 &
GAME=$!
for _ in $(seq 1 60); do sleep 0.5; [ -s "$W/off/logs/game.log" ] && grep -q "Setting up DLC" "$W/off/logs/game.log" && break; done
ok "disabled after it was enabled: the game runs" yes "$(kill -0 $GAME 2>/dev/null && echo yes || echo no)"
kill $GAME; wait
IRON="eu4cp_test_iron_nodlc.eu4"
if [ -f "$GAME_USER/save games/$IRON" ]; then
  prepare iron enabled no
  mkdir -p "$W/iron/save games"; cp "$GAME_USER/save games/$IRON" "$W/iron/save games/"
  tools/test/autotest.sh --copy "$COPY" --userdir "$W/iron" "$IRON" 3 120 > "$W/iron.out" 2>&1
  ok "an ironman game continues with the mod enabled" 1 "$(lines iron 'autotest: ok: 3 days')"
  ok "and the game does not call itself modded" 0 "$(cat "$W/iron/logs/"*.log | grep -c 'ironman in modded')"
  ok "with a matching checksum" 1 "$(lines iron 'game checksum matches')"
else echo "skip ironman: no $IRON"; fi

ok "the icon in the menu tells a newer version" 1 "$(lines new 'icon says version 9.9.9 is out')"
ok "clicking it and Yes opens the install page" "https://github.com/Togtja/eu4_community_patch#install" "$(cat "$W/opened" 2>/dev/null)"
ok "the mod's \"not running\" message is hidden" 1 "$(lines new 'not running" message is hidden')"
ok "with the mod the checksum matches" 1 "$(lines new 'game checksum matches')"
ok "without a newer version the icon opens the settings" 1 "$(lines current 'settings window opened')"
ok "and the patch runs" 1 "$(lines current 'enabled patch\(es\) installed')"
ok "disabled after it was enabled: the patch is off" 1 "$(lines off 'mod is not enabled, so the patch is off')"
ok "and patches nothing" 0 "$(lines off 'installed|resolved')"
ok "follow_mod = 0: the patch runs without the mod" 1 "$(lines ignored 'enabled patch\(es\) installed')"
[ $FAILED = 0 ] || for c in new current ignored iron; do echo "--- $c"; grep -E "companion|update_notice|autotest|ERROR|WARN" "$W/$c/eu4cp/eu4cp.log" | tail -8; done
exit $FAILED
