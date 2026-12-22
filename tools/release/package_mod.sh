#!/bin/bash
# Puts the companion mod together with the release it carries: mod/ and, in eu4cp/linux/ and eu4cp/windows/, the files of
# the packages in dist/ (package.sh), as src/core/Update.h expects them.
#
#   tools/release/package_mod.sh OUTPUT_FOLDER
#
# DIST=folder takes the packages from there. The mod gets the packages' version number.
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT=$(realpath -m "${1:?the folder to write the mod into}")
DIST=$(realpath "${DIST:-dist}")
[ ! -e "$OUT" ] || { echo "$OUT exists already" >&2; exit 2; }
mkdir -p "$OUT"
cp -R mod/. "$OUT/"
version=""
for platform in linux windows; do
  to="$OUT/eu4cp/$platform"
  if [ "$platform" = linux ]; then from="$DIST/eu4cp-linux-x86_64.tar.gz"; else from="$DIST/eu4cp-windows-x86_64.zip"; fi
  [ -f "$from" ] || continue
  mkdir -p "$to"
  if [ "$platform" = linux ]; then tar -xzf "$from" -C "$to"; else python3 -m zipfile -e "$from" "$to"; fi
  rm -f "$to/known_builds.txt" "$to/eu4cp_localisation/README.md"
  # The mod carries the licences too, but only what the installers put in the game's folder is listed for installing.
  (cd "$to" && find . -type f ! -name LICENSE ! -name THIRD_PARTY_NOTICES.txt -printf '%P\n' | LC_ALL=C sort | xargs -d '\n' sha256sum > ../sums && mv ../sums SHA256SUMS)
  carried=$(cat "$to/eu4cp_version.txt")
  [ -z "$version" ] || [ "$version" = "$carried" ] || { echo "the packages have different versions: $version and $carried" >&2; exit 1; }
  version=$carried
done
[ -n "$version" ] || { echo "no packages in $DIST: run tools/release/package.sh first" >&2; exit 2; }
echo "version = $version" > "$OUT/eu4cp/release.txt"
sed -i "s/^version=.*/version=\"$version\"/" "$OUT/descriptor.mod"
echo "$OUT: the companion mod with version $version"
