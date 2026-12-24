#!/bin/bash
# Runs a command, such as a test that starts the game, in an invisible desktop of its own: a KWin session with a virtual
# 1920x1080 screen, still drawn by the graphics card. Nothing appears on the real screen, and the test also runs while
# that screen is asleep (the game would otherwise wait for its first frame forever).
#   tools/test/headless.sh tools/test/autotest.sh --copy win eu4cp_test_nodlc.eu4 30
# EU4CP_HEADLESS_SIZE=WIDTHxHEIGHT changes the size, EU4CP_HEADLESS_SCREENS=2 makes two such screens side by side.
# Needs kwin_wayland and Xwayland (any KDE Plasma desktop).
set -euo pipefail
[ $# -gt 0 ] || { sed -n '2,7s/^# \?//p' "$0" >&2; exit 2; }
SIZE=${EU4CP_HEADLESS_SIZE:-1920x1080}
T=$(mktemp -d)
export EU4CP_HEADLESS_ID="$$.$RANDOM"
# The session's D-Bus starts desktop services (portal, wallet) that outlive it: stop everything that has our mark.
cleanup() {
  local env pid
  for env in /proc/[0-9]*/environ; do
    pid=${env#/proc/}; pid=${pid%/environ}
    if [ "$pid" != $$ ] && grep -qzxF "EU4CP_HEADLESS_ID=$EU4CP_HEADLESS_ID" "$env" 2>/dev/null; then
      kill "$pid" 2>/dev/null || true
    fi
  done
  rm -rf "$T"
}
trap cleanup EXIT
trap 'exit 143' TERM INT
# The command's output goes through pipes of its own: those services would otherwise keep the caller's output open, and
# whoever reads it would wait for them.
mkfifo "$T/out" "$T/err"
cat "$T/out" & OUT=$!
cat "$T/err" >&2 & ERR=$!
exec 8<>"$T/out" 9<>"$T/err"  # so the readers start at once, also if the desktop never does
{ echo '#!/bin/bash'; printf '%q ' "$@"; printf '>%q 2>%q\necho $? > %q\n' "$T/out" "$T/err" "$T/status"; } > "$T/run"
chmod +x "$T/run"
# Its own D-Bus session, so it does not meet the real desktop's KWin; its own Wayland socket name. In the background, so
# a signal to this script is handled at once.
dbus-run-session -- kwin_wayland --virtual --width "${SIZE%x*}" --height "${SIZE#*x}" --output-count "${EU4CP_HEADLESS_SCREENS:-1}" --no-lockscreen \
  --no-global-shortcuts --xwayland --socket "eu4cp-$$" --exit-with-session "$T/run" \
  </dev/null >"$T/kwin.log" 2>&1 8>&- 9>&- &
wait $! || true
exec 8>&- 9>&-
[ -f "$T/status" ] || { echo "the invisible desktop did not start:" >&2; tail -5 "$T/kwin.log" >&2; exit 1; }
wait $OUT $ERR
exit "$(cat "$T/status")"
