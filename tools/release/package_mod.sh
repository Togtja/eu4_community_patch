#!/bin/bash
# Puts the companion mod together with the release it carries: mod/ and, in eu4cp/linux/ and eu4cp/windows/, the files of
# the packages in dist/ (package.sh), as src/core/Update.h expects them.
#
#   tools/release/package_mod.sh OUTPUT_FOLDER
#
# DIST=folder takes the packages from there. The mod gets the packages' version number.
#
# The list of the files is signed with the author's key, which asks for its password; without that key the mod still tells
# players about the new version, but sends them to the install page. It has to be a key the release before this one knows
# (src/core/UpdateKeys.inc at its tag), as that is what players have. EU4CP_UPDATE_KEY_FILE names another key file, and
# EU4CP_TEST_UPDATE_KEY the public half (hex) to check with instead: for tests.
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT=$(realpath -m "${1:?the folder to write the mod into}")
DIST=$(realpath "${DIST:-dist}")
[ ! -e "$OUT" ] || { echo "$OUT exists already" >&2; exit 2; }
mkdir -p "$OUT"
cp -R mod/. "$OUT/"
rm "$OUT/README.md"
version=""
for platform in linux windows; do
  to="$OUT/eu4cp/$platform"
  if [ "$platform" = linux ]; then from="$DIST/eu4cp-linux-x86_64.tar.gz"; else from="$DIST/eu4cp-windows-x86_64.zip"; fi
  [ -f "$from" ] || continue
  mkdir -p "$to"
  if [ "$platform" = linux ]; then tar -xzf "$from" -C "$to"; else python3 -m zipfile -e "$from" "$to"; fi
  rm -f "$to/known_builds.txt" "$to/eu4cp_localisation/README.md"
  carried=$(cat "$to/eu4cp_version.txt")
  [ -z "$version" ] || [ "$version" = "$carried" ] || { echo "the packages have different versions: $version and $carried" >&2; exit 1; }
  version=$carried
done
[ -n "$version" ] || { echo "no packages in $DIST: run tools/release/package.sh first" >&2; exit 2; }
# The mod carries the licences too, but only what the installers put in the game's folder is listed for installing.
(cd "$OUT/eu4cp" && find . -mindepth 2 -type f ! -name LICENSE ! -name THIRD_PARTY_NOTICES.txt -printf '%P\n' | LC_ALL=C sort |
  xargs -d '\n' sha256sum > SHA256SUMS)
echo "version = $version" > "$OUT/eu4cp/release.txt"
sed -i "s/^version=.*/version=\"$version\"/" "$OUT/descriptor.mod"
echo 'picture="thumbnail.png"' >> "$OUT/descriptor.mod"
rsvg-convert -w 512 -h 512 gfx/eu4cp_workshop.svg -o "$OUT/thumbnail.png"

KEY="${EU4CP_UPDATE_KEY_FILE:-$HOME/.config/eu4cp/update_key.pem}" SUMS="$OUT/eu4cp/SHA256SUMS"
# The newest release before this version. Before the first one there is none: then the keys of this one.
BEFORE=$(printf '%s\n' "v$version" $(git tag -l 'v[0-9]*') | sort -uV | sed "/^v$version\$/,\$d" | tail -1)
LIST="${BEFORE:-HEAD}:src/core/UpdateKeys.inc"
known() { # whether the patch players have will accept the signature
  local key
  for key in ${EU4CP_TEST_UPDATE_KEY:-$(git show "$LIST" | sed -n 's/^KeyFromHex("\([0-9a-f]*\)").*/\1/p')}; do
    # The fixed start of an Ed25519 public key file, then the key.
    printf '%b' "$(sed 's/../\\x&/g' <<< "302a300506032b6570032100$key")" > "$PUBLIC"
    ! openssl pkeyutl -verify -pubin -keyform DER -inkey "$PUBLIC" -rawin -in "$SUMS" -sigfile "$SUMS.sig" > /dev/null 2>&1 || return 0
  done
  return 1
}
if [ -f "$KEY" ]; then
  echo "Signing with $KEY"
  PUBLIC=$(mktemp) && [ -f "$PUBLIC" ] || exit 1
  trap 'rm -f "${PUBLIC:?}"' EXIT
  openssl pkeyutl -sign -inkey "$KEY" -rawin -in "$SUMS" -out "$SUMS.sig"
  known || { rm -f "$SUMS.sig"; echo "$LIST does not have this key: the patch would refuse the update" >&2; exit 1; }
  echo "$OUT: the companion mod with version $version, signed"
else
  echo "$OUT: the companion mod with version $version, NOT signed (no $KEY): the patch will not install it"
fi
