#!/bin/bash
# Tests that the companion mod can bring an update (src/core/Update.h), in try_mod.sh's sandbox with its version 0.1.0
# installed and the mod carrying 0.2.0. Touches no real game or user folder; about two minutes after the first build.
#
#   tools/test/headless.sh tools/test/update_test.sh
set -uo pipefail
cd "$(dirname "$0")/../.." || exit
export EU4CP_TRY_DIR="$HOME/personal/games/eu4cp_update_test" EU4CP_TRY_NO_START=1
S="$EU4CP_TRY_DIR" LIB="$EU4CP_TRY_DIR/game/glibc-hwcaps/x86-64-v2" LOG="$EU4CP_TRY_DIR/user/eu4cp/eu4cp.log"
BIN=$(mktemp -d) && [ -d "$BIN" ] || exit 1
printf '#!/bin/sh\necho "$1" >> "%s/opened"\n' "$BIN" > "$BIN/xdg-open"; chmod +x "$BIN/xdg-open" # no real browser
# By its user folder: after a restart the game is called eu4, not ./eu4.
GAME=".*eu4 .*-userdir=$S/user.*"
stop() {
  pkill -x -f -- "$GAME" 2> /dev/null || return 0
  for _ in 1 2 3 4 5 6; do pgrep -x -f -- "$GAME" > /dev/null || return 0; sleep 0.5; done
  pkill -9 -x -f -- "$GAME" 2> /dev/null || true
}
trap 'stop; rm -rf "${BIN:?}"' EXIT
FAILED=0
ok() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1 (expected $2, got $3)"; FAILED=1; fi; }
version() { cat "$LIB/eu4cp_version.txt"; }
starts() { grep -c "Community Patch $1 (linux) starting" "$LOG" 2> /dev/null || true; }
play() { # ui steps
  EU4_DIR="$S/game" EU4CP_LIB="$LIB/libeu4cp.so" PATH="$BIN:$PATH" \
    tools/test/autotest.sh --copy steam --userdir "$S/user" --menu --ui "$1" 90 > "$S/run.out" 2>&1
}
ICON="wait 2; click mainmenu_panel_bottom/eu4cp_update_icon; wait 1" YES="click DefaultConfirm/AgreeButton" NO="click DefaultConfirm/DeclineButton"

CARRIED="$S/user/mod/eu4cp/eu4cp" # what the mod carries

tools/test/try_mod.sh outdated > /dev/null || exit
openssl genpkey -algorithm ed25519 | openssl pkeyutl -sign -inkey /dev/stdin -rawin -in "$CARRIED/SHA256SUMS" -out "$CARRIED/SHA256SUMS.sig"
play "$ICON; $YES; wait 1"
ok "signed by somebody else: Yes opens the install page" 1 "$(grep -c '#install' "$BIN/opened" 2> /dev/null)"
ok "and nothing is installed" 0.1.0 "$(version)"

tools/test/try_mod.sh outdated > /dev/null
printf half > "$CARRIED/linux/libeu4cp.so"
play "$ICON; $YES; wait 1"
ok "a half-downloaded update is not installed" 0.1.0 "$(version)"

tools/test/try_mod.sh outdated > /dev/null
play "$ICON; $YES; wait 2; $NO; wait 1"
ok "Yes installs the update" 0.2.0 "$(version)"
ok "the library is the mod's" "$(sha256sum < "$CARRIED/linux/libeu4cp.so")" "$(sha256sum < "$LIB/libeu4cp.so")"
ok "nothing is left beside it" 0 "$(find "$LIB" -name '*.eu4cp-*' | wc -l)"
ok "and no other file" 0 "$(find "$LIB" -name "LICENSE" -o -name "THIRD_PARTY*" | wc -l)"
ok "the game would load it" 1 "$(bash install.sh --status --game "$S/game" | grep -c 'version 0.2.0, installed')"
play "wait 5"
ok "the next start runs the new version" 1 "$(starts 0.2.0)"
ok "and has nothing more to tell" 1 "$(grep -c 'icon says version' "$LOG")"

tools/test/try_mod.sh outdated > /dev/null
play "$ICON; $YES; wait 2; $YES; wait 30" &
for _ in $(seq 1 120); do [ "$(starts 0.2.0)" = 1 ] && break; sleep 0.5; done
ok "Restart now starts the new version, in the same user folder" 1 "$(starts 0.2.0)"
ok "and no stray one" 0 "$(find "$S" -maxdepth 1 -name "user?*" | wc -l)"
ok "with its patches" 2 "$(grep -c 'enabled patch(es) installed' "$LOG")"
for _ in $(seq 1 60); do [ "$(grep -c "added to the main menu" "$LOG")" -gt 1 ] && break; sleep 0.5; done
ok "one game runs after it" 1 "$(pgrep -x -fc -- "$GAME")"
stop; wait
[ $FAILED = 0 ] || { tail -5 "$S/run.out"; grep -E "update|starting|ERROR|WARN" "$LOG" | tail -20 | cut -c1-200; }
[ $FAILED != 0 ] || tools/test/try_mod.sh clean > /dev/null
exit $FAILED
