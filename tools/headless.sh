#!/bin/bash
# Runs a command, such as a test that starts the game, in an invisible desktop of its own: a KWin session with a virtual
# 1920x1080 screen, still drawn by the graphics card. Nothing appears on the real screen, and the test also runs while
# that screen is asleep (the game would otherwise wait for its first frame forever).
#   tools/headless.sh tools/autotest.sh --copy win eu4cp_test_nodlc.eu4 30
# EU4CP_HEADLESS_SIZE=WIDTHxHEIGHT changes the size. Needs kwin_wayland and Xwayland (any KDE Plasma desktop).
set -euo pipefail
[ $# -gt 0 ] || { sed -n '2,6s/^# \?//p' "$0" >&2; exit 2; }
SIZE=${EU4CP_HEADLESS_SIZE:-1920x1080}
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
{ echo '#!/bin/bash'; printf '%q ' "$@"; printf '\necho $? > %q\n' "$T/status"; } > "$T/run"
chmod +x "$T/run"
# Its own D-Bus session, so it does not meet the real desktop's KWin; its own Wayland socket name.
dbus-run-session -- kwin_wayland --virtual --width "${SIZE%x*}" --height "${SIZE#*x}" --no-lockscreen \
  --no-global-shortcuts --xwayland --socket "eu4cp-$$" --exit-with-session "$T/run" 2>"$T/kwin.log" || true
[ -f "$T/status" ] || { echo "the invisible desktop did not start:" >&2; tail -5 "$T/kwin.log" >&2; exit 1; }
exit "$(cat "$T/status")"
