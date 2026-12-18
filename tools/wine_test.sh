#!/usr/bin/env bash
# Starts the Windows game under Wine with build-win/version.dll for SECONDS (default 90), then shows the start of
# this run's eu4cp log. One-time setup of the game folder (GOG installer unpacked with innoextract):
#   - copy app/missions/Incan_Missions.txt, app/userdir.txt and app/interface/settings.gfx up one level, as GOG's
#     install script does (without the first the checksum is 9e5b, not 491d);
#   - put d3dx9_43.dll and D3DCompiler_43.dll from __redist/DirectX/Jun2010_*_x64.cab (cabextract) next to eu4.exe:
#     Wine's own d3dx9 cannot compile the game's shaders.
# Usage: tools/wine_test.sh [SECONDS]   (EU4CP_WIN_GAME, WINEPREFIX override the folders)
# The game window is put on screen EU4CP_WIN_SCREEN (default DP-3; "" leaves it where it opens), so a game on the
# main screen is not covered. On KDE this loads a KWin script for the run and unloads it afterwards.
set -euo pipefail
GAME=${EU4CP_WIN_GAME:-$HOME/personal/games/EU4_GOG/windows}
export WINEPREFIX=${WINEPREFIX:-$HOME/personal/games/EU4_GOG/wineprefix}
SECONDS_TO_RUN=${1:-90}
DLL="$(cd "$(dirname "$0")/.." && pwd)/build-win/version.dll"
[ -f "$DLL" ] || { echo "no $DLL: build with cmake/mingw-w64.cmake first" >&2; exit 2; }
cp "$DLL" "$GAME/version.dll"
LOG="$WINEPREFIX/drive_c/users/$USER/Documents/Paradox Interactive/Europa Universalis IV GOG/eu4cp/eu4cp.log"
START=$( [ -f "$LOG" ] && wc -l < "$LOG" || echo 0)
SCREEN=${EU4CP_WIN_SCREEN-DP-3}
KWIN_SCRIPT=""
if [ -n "$SCREEN" ] && command -v qdbus6 >/dev/null; then
    # "2560/597x1440/336+880+0  DP-3" -> 880 0 2560 1440
    read -r X Y W H < <(xrandr --listmonitors 2>/dev/null | awk -v s="$SCREEN" '$NF == s {
        split($3, a, /[\/x+]/); print a[5], a[6], a[1], a[3] }')
    if [ -n "${X:-}" ]; then
        KWIN_SCRIPT="eu4cp_wine_screen_$$"
        JS=$(mktemp --suffix=.js)
        cat > "$JS" <<JS
function place(w) {
    if (w.resourceClass == "eu4.exe")
        w.frameGeometry = {x: $X, y: $Y, width: $W, height: $H};
    if (w.resourceClass == "eu4.exe")
        print("eu4cp: placed eu4.exe at " + w.frameGeometry.x + "," + w.frameGeometry.y + " " + w.frameGeometry.width + "x" + w.frameGeometry.height + " on " + w.output.name);
}
workspace.windowList().forEach(place);
workspace.windowAdded.connect(place);
JS
        id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$JS" "$KWIN_SCRIPT")
        qdbus6 org.kde.KWin "/Scripting/Script$id" org.kde.kwin.Script.run >/dev/null
    else
        echo "screen $SCREEN not found; the window stays where it opens" >&2
    fi
fi
unload() {
    [ -n "$KWIN_SCRIPT" ] && qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript "$KWIN_SCRIPT" >/dev/null
    [ -n "${JS:-}" ] && rm -f "$JS"
    return 0
}
trap unload EXIT

cd "$GAME"
WINEDEBUG=-all WINEDLLOVERRIDES="version=n,b;d3dx9_43=n,b;d3dcompiler_43=n,b" \
    timeout "$SECONDS_TO_RUN" wine eu4.exe -skiplauncher >/dev/null 2>&1 || true
wineserver -k 2>/dev/null || true
tail -n +"$((START + 1))" "$LOG" | grep -vE 'needs .* (which was not found|which is not known); skipped$' || true
