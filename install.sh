#!/bin/bash
# Installs, updates or removes the EU4 Community Patch on Linux (Steam, GOG, and the Windows game under Proton).
#
#   curl -fsSL https://raw.githubusercontent.com/Togtja/eu4_community_patch/main/install.sh | bash
#
# shows what is installed and asks what to do. With an option it asks nothing: ... | bash -s -- --update (see usage below).
#
# It only adds files to the game's folder and changes none of the game's own, so Steam's "Verify integrity of game
# files" leaves the patch in place. It needs no administrator rights. How the game loads it: src/loader/linux/loader.c.
set -euo pipefail

REPO="Togtja/eu4_community_patch"
APP=236850
LINUX_FILES=(libpops_api.so libpops_api_game.so libeu4cp.so eu4cp_localisation eu4cp_version.txt)
WINDOWS_FILES=(version.dll eu4cp_localisation eu4cp_version.txt)
HWCAPS=glibc-hwcaps/x86-64-v2

say()  { printf '%s\n' "$*"; }
warn() { printf 'Note: %s\n' "$*" >&2; }
die()  { printf 'Error: %s\n' "$*" >&2; exit 1; }
usage() {
  cat <<'USAGE'
Installs, updates or removes the EU4 Community Patch. Without an action it shows a menu.

  --install, --update   install the newest version, or replace an older one with it
  --uninstall           remove the patch (your settings in the game's user folder stay)
  --status              only say what is installed where
  --game DIR            the game's folder, if it is not found by itself
  --version X           that version instead of the newest
  --from DIR            take the release files from DIR instead of GitHub (testing)
  --yes                 with several copies of the game: all of them, without asking
USAGE
}

# Questions go to the terminal: with "curl | bash", standard input is this script.
has_terminal() { { : > /dev/tty; } 2>/dev/null; }
ask() { printf '%s' "$1" > /dev/tty && IFS= read -r REPLY < /dev/tty; } # the answer is in REPLY

# --- finding the game ---------------------------------------------------------------------------------------------
# Prints "<game folder>|<Steam library, or empty>" for each copy.
find_games() {
  local root library dir
  for root in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.steam/root" \
              "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam" "$HOME/snap/steam/common/.local/share/Steam"; do
    [ -f "$root/steamapps/libraryfolders.vdf" ] || continue
    { printf '%s\n' "$root"; sed -n 's/^[[:space:]]*"path"[[:space:]]*"\(.*\)"[[:space:]]*$/\1/p' "$root/steamapps/libraryfolders.vdf"; } |
      while IFS= read -r library; do
        [ -f "$library/steamapps/appmanifest_$APP.acf" ] || continue
        dir=$(sed -n 's/^[[:space:]]*"installdir"[[:space:]]*"\(.*\)"[[:space:]]*$/\1/p' "$library/steamapps/appmanifest_$APP.acf" | head -1)
        is_game "$library/steamapps/common/$dir" && printf '%s|%s\n' "$(realpath "$library/steamapps/common/$dir")" "$(realpath "$library")"
      done || true
  done
  for root in "$HOME/GOG Games/Europa Universalis IV" "$HOME/Games/Europa Universalis IV" "$HOME/Games/Heroic/Europa Universalis IV"; do
    for dir in "$root" "$root/game"; do
      if is_game "$dir"; then printf '%s|\n' "$(realpath "$dir")"; fi
    done
  done
}
is_game() { [ -f "$1/eu4" ] || [ -f "$1/eu4.exe" ]; }

# --- the release files --------------------------------------------------------------------------------------------
fetch() { # file
  if [ -n "$FROM" ]; then cp "$FROM/$1" "$TMP/$1" || die "no $1 in $FROM"; return; fi
  local base="https://github.com/$REPO/releases/latest/download"
  [ -z "$VERSION" ] || base="https://github.com/$REPO/releases/download/v${VERSION#v}"
  if command -v curl >/dev/null; then curl -fsSL --proto '=https' -o "$TMP/$1" "$base/$1"
  else wget -q -O "$TMP/$1" "$base/$1"; fi || die "could not download $base/$1"
}
newest_version() { # empty if it cannot be found out
  local url=""
  if [ -n "$VERSION" ]; then printf '%s' "${VERSION#v}"; return; fi
  if [ -n "$FROM" ]; then tar -xzOf "$FROM/eu4cp-linux-x86_64.tar.gz" ./eu4cp_version.txt 2>/dev/null || true; return; fi
  # .../releases/latest leads to .../releases/tag/v1.2.3
  if command -v curl >/dev/null; then url=$(curl -fsSLI --proto '=https' --max-time 10 -o /dev/null -w '%{url_effective}' "https://github.com/$REPO/releases/latest" 2>/dev/null || true)
  else url=$(wget -S --spider --timeout=10 "https://github.com/$REPO/releases/latest" 2>&1 | sed -n 's/^ *[Ll]ocation: *//p' | tail -1 || true); fi
  case "$url" in */releases/tag/v*) printf '%s' "${url##*/releases/tag/v}" ;; esac
}
unpack() { # linux|windows: into $TMP/<platform>, once
  [ ! -d "$TMP/$1" ] || return 0
  local file=eu4cp-linux-x86_64.tar.gz
  [ "$1" = linux ] || file=eu4cp-windows-x86_64.zip
  [ -f "$TMP/SHA256SUMS" ] || fetch SHA256SUMS
  fetch "$file"
  (cd "$TMP" && grep -F "  $file" SHA256SUMS | sha256sum -c --quiet - >/dev/null 2>&1) || die "$file is damaged (its checksum is wrong); try again"
  mkdir "$TMP/$1"
  if [ "$1" = linux ]; then tar -xzf "$TMP/$file" -C "$TMP/$1"
  elif command -v unzip >/dev/null; then unzip -q "$TMP/$file" -d "$TMP/$1"
  elif command -v bsdtar >/dev/null; then bsdtar -xf "$TMP/$file" -C "$TMP/$1"
  elif command -v python3 >/dev/null; then python3 -m zipfile -e "$TMP/$file" "$TMP/$1"
  else die "unzip is needed to unpack $file"; fi
}

# --- one copy of the game -----------------------------------------------------------------------------------------
ours() { grep -qaF "EU4 Community Patch" "$1"; } # a DLL of ours, of any version
version_in() { cat "$1/eu4cp_version.txt" 2>/dev/null || true; }

# Copies beside the target first, so an interrupted run leaves no half-written library.
put() { # source, target folder
  local name; name=$(basename "$1")
  rm -rf "${2:?}/${name:?}.new"; cp -R "$1" "$2/$name.new"; rm -rf "${2:?}/${name:?}"; mv "$2/$name.new" "$2/$name"
}

check_build() { # platform, executable
  local hash; hash=$(sha256sum "$2" | cut -d' ' -f1)
  if ! grep -q "^$1 $hash " "$TMP/$1/known_builds.txt"; then
    warn "this version of the game is not one the patch knows, so the patch will switch itself off in it. Supported:"
    sed -n "s/^$1 [0-9a-f]* /  /p" "$TMP/$1/known_builds.txt" >&2
  fi
}

install_linux() { # game folder
  local to="$1/$HWCAPS" file
  unpack linux
  check_build linux "$1/eu4"
  [ -f "$1/libpops_api.so" ] || die "$1 has no libpops_api.so; is the game complete?"
  mkdir -p "$to"
  for file in eu4cp_localisation eu4cp_version.txt libeu4cp.so; do put "$TMP/linux/$file" "$to"; done
  ln -sfn ../../libpops_api.so "$to/libpops_api_game.so"
  [ -e "$1/x86_64" ] || ln -s "$HWCAPS" "$1/x86_64" # for glibc before 2.33
  put "$TMP/linux/libpops_api.so" "$to" # last: from here on the game loads the patch
  loads_linux "$1" || warn "the game does not load the patch on this computer. Please report this with the output of: ldd --version"
}
loads_linux() { (cd "$1" && env -u LD_PRELOAD LD_TRACE_LOADED_OBJECTS=1 ./eu4 2>/dev/null) | grep "libpops_api_game.so => /" >/dev/null; } # not -q: it stops reading early
remove_linux() {
  local file
  for file in "${LINUX_FILES[@]}"; do rm -rf "${1:?}/$HWCAPS/$file"; done
  if [ "$(readlink "$1/x86_64" 2>/dev/null)" = "$HWCAPS" ]; then rm "$1/x86_64"; fi
  rmdir "$1/$HWCAPS" "$1/glibc-hwcaps" 2>/dev/null || true
}

# Proton takes its own version.dll unless the prefix says otherwise; this says so for eu4.exe only.
proton_override() { # user.reg, on|off
  # Through the environment: awk -v would read the backslashes as escapes.
  SECTION='[Software\\Wine\\AppDefaults\\eu4.exe\\DllOverrides]' VALUE='"version"="native,builtin"' awk -v on="$2" '
    BEGIN { section = ENVIRON["SECTION"]; value = ENVIRON["VALUE"] }
    pending && $0 !~ /^#/ { print value; pending = 0 }
    index($0, section) == 1 { inside = found = 1; pending = (on == "on"); print; next }
    /^\[/ { inside = 0 }
    inside && $0 == value { next }
    { print }
    END { if (pending) print value; else if (on == "on" && !found) printf "\n%s\n%s\n", section, value }' "$1" > "$1.eu4cp" &&
    cat "$1.eu4cp" > "$1"
  rm -f "$1.eu4cp"
}
install_windows() { # game folder, Steam library
  local file reg="$2/steamapps/compatdata/$APP/pfx/user.reg"
  unpack windows
  check_build windows "$1/eu4.exe"
  if [ -f "$1/version.dll" ] && ! ours "$1/version.dll"; then
    warn "$1 already has another mod's version.dll; it was left alone and the patch not installed there."
    return 1
  fi
  for file in eu4cp_localisation eu4cp_version.txt version.dll; do put "$TMP/windows/$file" "$1"; done
  if [ -n "$2" ] && [ -f "$reg" ]; then proton_override "$reg" on
  elif [ -n "$2" ]; then warn "start the game once with Proton, then run this again: Proton's folder for it does not exist yet."
  else warn "under Wine, set version to \"native, builtin\" for eu4.exe in winecfg (Libraries)."; fi
}
remove_windows() {
  local file reg="$2/steamapps/compatdata/$APP/pfx/user.reg"
  if [ -f "$1/version.dll" ] && ! ours "$1/version.dll"; then return; fi
  for file in "${WINDOWS_FILES[@]}" version.dll.eu4cp-old; do rm -rf "${1:?}/$file"; done # the last: replaced by an update
  if [ -n "$2" ] && [ -f "$reg" ]; then proton_override "$reg" off; fi
}

status() { # game folder
  local v
  if [ -f "$1/eu4" ]; then
    v=$(version_in "$1/$HWCAPS")
    if [ -z "$v" ]; then say "$1: not installed"
    elif loads_linux "$1"; then say "$1: version $v, installed"
    else say "$1: version $v is there, but the game does not load it; run the installer again"; fi
  fi
  if [ -f "$1/eu4.exe" ]; then v=$(version_in "$1"); say "$1 (Windows game): ${v:+version }${v:-not installed}"; fi
}

installed_versions() { # of every copy found, one per line
  local entry dir
  for entry in "${games[@]}"; do
    dir="${entry%|*}"
    version_in "$dir/$HWCAPS"
    if [ -f "$dir/version.dll" ] && ours "$dir/version.dll"; then version_in "$dir"; fi
  done
}

menu() { # sets action
  local entry versions newest what
  say "EU4 Community Patch"
  say ""
  for entry in "${games[@]}"; do status "${entry%|*}"; done
  versions=$(installed_versions | sort -u)
  newest=$(newest_version)
  if [ -z "$versions" ]; then what="Install${newest:+ version $newest}"
  elif [ -n "$newest" ] && [ "$versions" = "$newest" ]; then what="Install version $newest again (it is the newest)"
  else what="Update${newest:+ to version $newest}"; fi
  say ""
  say "  1) $what"
  [ -z "$versions" ] || say "  2) Uninstall"
  say "  q) Quit"
  while :; do
    ask "Choose [1]: " || { action=quit; return; }
    case "$REPLY" in
      ""|1) action=install; return ;;
      2) if [ -n "$versions" ]; then action=uninstall; return; fi ;;
      [qQ]*) action=quit; return ;;
    esac
  done
}

# --- main ---------------------------------------------------------------------------------------------------------
# In a function called on the last line, so a download cut off half way does nothing.
main() {
  local action="" game="" yes="" entry dir library done=0
  FROM="" VERSION=""
  while [ $# -gt 0 ]; do
    case "$1" in
      --install|--update) action=install ;;
      --uninstall) action=uninstall ;;
      --status) action=status ;;
      --yes) yes=1 ;;
      --game|--from|--version)
        [ $# -ge 2 ] || die "$1 needs a value"
        case "$1" in --game) game="$2" ;; --from) FROM="$(realpath "$2")" ;; --version) VERSION="$2" ;; esac
        shift ;;
      -h|--help) usage; return ;;
      *) die "unknown option $1" ;;
    esac
    shift
  done
  [ "$(id -u)" != 0 ] || die "do not run this as root; it needs no administrator rights"
  [ "$(uname -m)" = x86_64 ] || die "the game and the patch are for x86-64 only"

  local games=()
  if [ -n "$game" ]; then
    is_game "$game" || die "no eu4 or eu4.exe in $game"
    game=$(realpath "$game")
    while IFS= read -r entry; do [ "${entry%|*}" != "$game" ] || games=("$entry"); done < <(find_games)
    [ ${#games[@]} -gt 0 ] || games=("$game|")
  else
    while IFS= read -r entry; do games+=("$entry"); done < <(find_games | sort -u)
  fi
  [ ${#games[@]} -gt 0 ] || die "Europa Universalis IV was not found. Say where it is: ... | bash -s -- --game \"/path/to/Europa Universalis IV\""
  if [ -z "$action" ]; then
    if has_terminal; then menu; else action=install; fi
  fi
  [ "$action" != quit ] || return 0
  if [ "$action" != status ] && { pgrep -x eu4 || pgrep -x eu4.exe; } >/dev/null; then die "close the game first"; fi

  TMP=$(mktemp -d)
  trap 'rm -rf "$TMP"' EXIT
  for entry in "${games[@]}"; do
    dir="${entry%|*}" library="${entry##*|}"
    if [ "$action" = status ]; then status "$dir"; continue; fi
    if [ ${#games[@]} -gt 1 ] && [ -z "$yes" ]; then
      has_terminal || die "more than one copy of the game; choose with --game DIR or take all with --yes"
      ask "$([ $action = install ] && echo "Install into" || echo "Uninstall from") $dir? [Y/n] "
      case "$REPLY" in [nN]*) continue ;; esac
    fi
    [ -w "$dir" ] || die "cannot write to $dir"
    if [ "$action" = uninstall ]; then
      if [ -f "$dir/eu4" ]; then remove_linux "$dir"; fi
      if [ -f "$dir/eu4.exe" ]; then remove_windows "$dir" "$library"; fi
      say "Removed from $dir"
    else
      if [ -f "$dir/eu4" ]; then install_linux "$dir"; fi
      if [ -f "$dir/eu4.exe" ]; then install_windows "$dir" "$library" || continue; fi
      status "$dir"
    fi
    done=1
  done
  [ "$action" != status ] && [ $done = 1 ] || return 0
  if grep -qs "libeu4cp.so" "$HOME"/.local/share/Steam/userdata/*/config/localconfig.vdf; then
    warn "Steam still has a launch option naming libeu4cp.so. It is no longer needed: clear it in EU4's Properties, General."
  fi
  if [ "$action" = install ]; then say "Done. Start the game as usual; the patch's settings are under Settings, Game, \"Community Patch\"."
  else say "Done. Your settings and log stay in the game's user folder (eu4cp/); delete that folder if you do not want them."; fi
}
main "$@"
