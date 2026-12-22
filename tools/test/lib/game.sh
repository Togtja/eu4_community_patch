# Sourced by the test scripts: where each copy of the game is, no sound from test games, and Wine for the Windows one.

# --- Copies of the game ---
# game_copy steam|gog|win|steamwin sets
#   GAME_DIR    the game folder; EU4_DIR, EU4_GOG_DIR, EU4CP_WIN_GAME and EU4CP_STEAM_WIN_GAME override the defaults below
#   GAME_USER   its user folder (saves, settings, eu4cp/); the GOG builds have their own, the
#               Windows one in the Wine prefix
#   GAME_USERDIR  the same if the game must be told (-userdir=...), else empty: Steam's Linux game plays tests in a
#               profile of its own, EU4CP_STEAM_USERDIR, if that folder exists, as the usual one has real saves in it
#   GAME_LIB    this repository's build for it; EU4CP_LIB overrides it, to test another build
#   GAME_ENV    environment variables it needs
#   GAME_WINE   "wine" or "proton" for a Windows copy, else empty (start and stop it with wine_game, wine_kill)
# win is GOG's Windows game; steamwin is Steam's (depot 236852, a build of its own), in a folder of symlinks to the
# Linux Steam install's game files with the Windows depot's files and GOG's two DirectX DLLs (see below) beside them.
# Steam's build needs a Steam client (else it waits at a "Steam is not running" message box), so it runs with Proton
# (EU4CP_PROTON, default Proton Experimental), which connects it to the running Linux Steam client, in a prefix of its
# own (EU4CP_STEAM_WIN_COMPAT). Steam must be running and logged in.
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
WIN_GAME=${EU4CP_WIN_GAME:-$HOME/personal/games/EU4_GOG/windows}
STEAM_WIN_GAME=${EU4CP_STEAM_WIN_GAME:-$HOME/personal/games/EU4_SteamWin}
PROTON=${EU4CP_PROTON:-$HOME/.local/share/Steam/steamapps/common/Proton - Experimental}
STEAM_WIN_COMPAT=${EU4CP_STEAM_WIN_COMPAT:-$HOME/personal/games/EU4_SteamWin_compat}
STEAM_USERDIR=${EU4CP_STEAM_USERDIR:-$HOME/personal/games/eu4cp_steam_test_profile}
# shellcheck disable=SC2034  # used by the scripts that source this file
game_copy() {
    local users="${XDG_DATA_HOME:-$HOME/.local/share}/Paradox Interactive"
    GAME_LIB="${EU4CP_LIB:-$REPO/build/libeu4cp.so}"
    GAME_ENV=()
    GAME_WINE=""
    GAME_USERDIR=""
    case "$1" in
      steam) GAME_DIR="${EU4_DIR:-$HOME/.local/share/Steam/steamapps/common/Europa Universalis IV}"
             GAME_USER="$users/Europa Universalis IV"
             if [ -d "$STEAM_USERDIR" ]; then GAME_USERDIR="$STEAM_USERDIR" GAME_USER="$STEAM_USERDIR"; fi
             GAME_ENV=(SteamAppId=236850 SteamGameId=236850) ;;
      gog)   GAME_DIR="${EU4_GOG_DIR:-$HOME/personal/games/EU4_GOG/linux/data/noarch/game}"
             GAME_USER="$users/Europa Universalis IV GOG" ;;
      win)   GAME_DIR="$WIN_GAME"
             GAME_USER="$WINEPREFIX/drive_c/users/$USER/Documents/Paradox Interactive/Europa Universalis IV GOG"
             GAME_LIB="${EU4CP_LIB:-$REPO/build-win/version.dll}"
             GAME_WINE=wine ;;
      steamwin) GAME_DIR="$STEAM_WIN_GAME"
             GAME_USER="$STEAM_WIN_COMPAT/pfx/drive_c/users/steamuser/Documents/Paradox Interactive/Europa Universalis IV"
             GAME_LIB="${EU4CP_LIB:-$REPO/build-win/version.dll}"
             GAME_WINE=proton ;;
      *) echo "the copy of the game must be steam, gog, win or steamwin, not \"$1\"" >&2; return 2 ;;
    esac
    [ -f "$GAME_LIB" ] || { echo "no $GAME_LIB: build first" >&2; return 2; }
}

# --- Sound ---
# The game started by a script plays into a silent sink of its own, so a test does not play the game's music on the
# speakers. EU4CP_SOUND=1 keeps the sound. Needs pactl (PulseAudio or PipeWire's pulse server); without it the sound
# stays on.
EU4CP_MUTE_MODULE=""
mute_start() {
    [ "${EU4CP_SOUND:-0}" = 1 ] && return 0
    command -v pactl >/dev/null || return 0
    local name="eu4cp_mute_$$"
    EU4CP_MUTE_MODULE=$(pactl load-module module-null-sink "sink_name=$name" \
        "sink_properties=device.description=eu4cp-test-mute" 2>/dev/null) || return 0
    export PULSE_SINK="$name"
}
mute_stop() {
    [ -n "$EU4CP_MUTE_MODULE" ] && pactl unload-module "$EU4CP_MUTE_MODULE" 2>/dev/null
    EU4CP_MUTE_MODULE=""
    return 0
}

# --- The Windows game under Wine ---
# One-time setup of the game folder (GOG installer unpacked with innoextract):
#   - copy app/missions/Incan_Missions.txt, app/userdir.txt and app/interface/settings.gfx up one level, as GOG's
#     install script does (without the first the checksum is 9e5b, not 491d);
#   - put d3dx9_43.dll and D3DCompiler_43.dll from __redist/DirectX/Jun2010_*_x64.cab (cabextract) next to eu4.exe:
#     Wine's own d3dx9 cannot compile the game's shaders.
# EU4CP_WIN_GAME and WINEPREFIX override the folders. The game runs in a Wine virtual desktop the size of screen
# EU4CP_WIN_SCREEN (default DP-3; "" for no desktop, the window then opens where the game puts it), and that desktop
# window is put on the screen, so a game on the main screen is not covered: the game can move its own window only
# inside the desktop. On KDE the desktop window is placed by a KWin script loaded for the run, unloaded by
# wine_screen_stop.
export WINEPREFIX=${WINEPREFIX:-$HOME/personal/games/EU4_GOG/wineprefix}
export WINEDLLOVERRIDES="version=n,b;d3dx9_43=n,b;d3dcompiler_43=n,b"

# Copies the DLL ($1) into the Windows copy's game folder (GAME_DIR) as version.dll, with the translations the build puts next to it
# (settings_menu reads them from eu4cp_localisation beside the DLL).
wine_install_dll() {
    [ -f "$1" ] || { echo "no $1: build with cmake/mingw-w64.cmake first" >&2; return 2; }
    cp "$1" "$GAME_DIR/version.dll"
    local translations; translations="$(dirname "$1")/eu4cp_localisation"
    [ ! -d "$translations" ] || { rm -rf "${GAME_DIR:?}/eu4cp_localisation" && cp -r "$translations" "$GAME_DIR/"; }
}

# Runs the Windows copy's eu4.exe with the arguments, in the foreground (the caller puts it in the background).
wine_game() {
    if [ "$GAME_WINE" = proton ]; then
        mkdir -p "$STEAM_WIN_COMPAT"
        (cd "$GAME_DIR" && exec env STEAM_COMPAT_DATA_PATH="$STEAM_WIN_COMPAT" \
            STEAM_COMPAT_CLIENT_INSTALL_PATH="$HOME/.local/share/Steam" SteamAppId=236850 SteamGameId=236850 \
            WINEDEBUG="${EU4CP_WINEDEBUG:--all}" python3 "$PROTON/proton" run "$GAME_DIR/eu4.exe" "$@")
    else
        (cd "$GAME_DIR" && WINEDEBUG="${EU4CP_WINEDEBUG:--all}" exec wine eu4.exe "$@")
    fi
}

# Stops the Windows copy's Wine (all of its prefix's programs).
wine_kill() {
    if [ "$GAME_WINE" = proton ]; then
        WINEPREFIX="$STEAM_WIN_COMPAT/pfx" "$PROTON/files/bin/wineserver" -k 2>/dev/null || true
    else
        wineserver -k 2>/dev/null || true
    fi
}

wine_screen_start() {
    KWIN_SCRIPT=""
    W="" H=""
    SCREEN=${EU4CP_WIN_SCREEN-DP-3}
    KWIN_SCRIPT=""
    if [ -n "$SCREEN" ] && command -v qdbus6 >/dev/null; then
        # In pixels, as X11 and so Wine see the screen: "2560/597x1440/336+880+0  DP-3" -> 2560 1440
        read -r W H < <(xrandr --listmonitors 2>/dev/null | awk -v s="$SCREEN" '$NF == s {
            split($3, a, /[\/x+]/); print a[1], a[3] }') || true  # no such screen: read fails
        # In KWin's own (scaled) coordinates, where the window is placed: "Geometry: 704,0 2048x1152"
        read -r X Y LW LH < <(kscreen-doctor -o 2>/dev/null | sed 's/\x1b\[[0-9;]*m//g' | awk -v s="$SCREEN" '
            $1 == "Output:" { on = ($3 == s) } on && $1 == "Geometry:" { split($2 "," $3, a, /[,x]/); print a[1], a[2], a[3], a[4]; exit }') || true
        if [ -n "${X:-}" ] && [ -n "${W:-}" ]; then
            KWIN_SCRIPT="eu4cp_wine_screen_$$"
            JS=$(mktemp --suffix=.js)
            cat > "$JS" <<JS
function report(w) {
    var g = w.frameGeometry;
    print("eu4cp: " + w.resourceClass + " at " + g.x + "," + g.y + " " + g.width + "x" + g.height + " on " + w.output.name);
}
function place(w) {
    if (w.resourceClass != "explorer.exe" && w.resourceClass != "eu4.exe")
        return;
    w.noBorder = true;
    w.frameGeometry = {x: $X, y: $Y, width: $LW, height: $LH};
    report(w);
    w.frameGeometryChanged.connect(function () { report(w); });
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
    # The prefix's virtual desktop (HKCU\Software\Wine\Explorer "Desktop" = "Default"), the size of the screen.
    # (Proton's prefix: none; Proton opens the game's own window.)
    if [ "${GAME_WINE:-}" = proton ]; then
        :
    elif [ -n "${W:-}" ]; then
        WINEDEBUG=-all wine reg add 'HKCU\Software\Wine\Explorer\Desktops' /v Default /d "${W}x${H}" /f >/dev/null 2>&1
        WINEDEBUG=-all wine reg add 'HKCU\Software\Wine\Explorer' /v Desktop /d Default /f >/dev/null 2>&1
    else
        WINEDEBUG=-all wine reg delete 'HKCU\Software\Wine\Explorer' /v Desktop /f >/dev/null 2>&1 || true
    fi
}

wine_screen_stop() {
    [ -n "${KWIN_SCRIPT:-}" ] && qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript "$KWIN_SCRIPT" >/dev/null
    [ -n "${JS:-}" ] && rm -f "$JS"
    wine_kill
    return 0
}
