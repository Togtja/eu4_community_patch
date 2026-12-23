#!/bin/bash
# Uploads the companion mod, as package_mod.sh put it together, to the Steam Workshop with Valve's steamcmd.
#
#   tools/release/upload_mod.sh FOLDER STEAM_LOGIN_NAME ["change note"]
#
# steamcmd asks for the password and Steam Guard the first time and then remembers the login. The first upload
# makes a new item that only its author sees, and writes its number into mod/descriptor.mod, to be committed; later ones
# update that item. The page's text is workshop.txt; who can see the item is changed on the page.
set -euo pipefail
MOD=$(realpath "${1:?the folder package_mod.sh wrote}") LOGIN=${2:?the Steam login name}
cd "$(dirname "$0")/../.."
field() { sed -n "s/^$1=\"\(.*\)\".*/\1/p" "$2" | tr -d '\r'; }
version=$(field version "$MOD/descriptor.mod") item=$(field remote_file_id mod/descriptor.mod)
command -v steamcmd > /dev/null || { echo "steamcmd is not installed" >&2; exit 2; }
[ -s "$MOD/eu4cp/SHA256SUMS.sig" ] || { echo "$MOD is not signed: the patch would not install this update" >&2; exit 2; }
! grep -q '["\\]' <<< "$(cat tools/release/workshop.txt)${3:-}" || { echo 'no " or \ in the texts, steamcmd cannot read them' >&2; exit 2; }
WORK=$(mktemp -d) && [ -d "$WORK" ] || exit 1
trap 'rm -rf "${WORK:?}"' EXIT
{
  printf '"workshopitem"\n{\n"appid" "236850"\n"publishedfileid" "%s"\n' "${item:-0}"
  [ -n "$item" ] || printf '"visibility" "2"\n'
  printf '"contentfolder" "%s"\n"previewfile" "%s"\n' "$MOD" "$MOD/thumbnail.png"
  printf '"title" "%s"\n"description" "%s"\n' "$(field name mod/descriptor.mod)" "$(cat tools/release/workshop.txt)"
  printf '"changenote" "%s"\n}\n' "${3:-Version $version}"
} > "$WORK/item.vdf"
echo "Logging in to Steam as $LOGIN. Have the Steam app on your phone open: if this stops at \"Logging in user\", confirm the"
echo "login there within a minute. steamcmd says so only afterwards."
steamcmd +login "$LOGIN" +quit || { echo "the login failed; nothing was uploaded" >&2; exit 1; }
# In a terminal of its own that keeps a log: steamcmd does not show its questions when its output goes to a program.
script -qec "$(printf '%q ' steamcmd +login "$LOGIN" +workshop_build_item "$WORK/item.vdf" +quit)" "$WORK/log"
grep -q "Success\." "$WORK/log" || { echo "the upload failed" >&2; exit 1; }
[ -z "$item" ] || exit 0
item=$(sed -n 's/^[[:space:]]*"publishedfileid"[[:space:]]*"\([1-9][0-9]*\)".*/\1/p' "$WORK/item.vdf")
[ -n "$item" ] || { echo "uploaded, but steamcmd did not say the item's number: add remote_file_id=\"...\" to mod/descriptor.mod" >&2; exit 1; }
printf 'remote_file_id="%s"\n' "$item" >> mod/descriptor.mod
echo "https://steamcommunity.com/sharedfiles/filedetails/?id=$item - its number is now in mod/descriptor.mod: commit that"
