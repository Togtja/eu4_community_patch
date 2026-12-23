#!/bin/bash
# Builds the release files into dist/: what install.sh and install.ps1 download from a GitHub release.
#
#   tools/release/package.sh [linux|windows]...    (default: both)
#
#   eu4cp-linux-x86_64.tar.gz    the loader (libpops_api.so), libeu4cp.so, translations
#   eu4cp-windows-x86_64.zip     version.dll, translations
#   SHA256SUMS                   of the files in dist/
#
# DIST=folder writes there instead. EU4CP_TEST_VERSION=1.2.3 builds with that version number, to try out updating, and
# EU4CP_TEST_UPDATE_KEY=hex then takes updates signed with that key (tools/test/lib/packages.sh).
#
# The Linux library needs at least the glibc of the system it is built on: package_in_docker.sh builds it on an old one,
# for releases (.github/workflows/release.yml). A plain build is for testing (install.sh --from dist).
set -euo pipefail
cd "$(dirname "$0")/../.."
[ $# -gt 0 ] || set -- linux windows
VERSION=${EU4CP_TEST_VERSION:-$(sed -n 's/^project(eu4cp VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)}
DIST=$(realpath -m "${DIST:-dist}")
mkdir -p "$DIST"

package() { # linux|windows
  local build="build-release/$1${EU4CP_TEST_VERSION:+-test}" stage args=(-DEU4CP_TEST_VERSION="${EU4CP_TEST_VERSION:-}" -DEU4CP_TEST_UPDATE_KEY="${EU4CP_TEST_UPDATE_KEY:-}")
  [ "$1" = windows ] && args+=(-DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/mingw-w64.cmake")
  cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DEU4CP_BUILD_TESTS=OFF "${args[@]}" > /dev/null
  cmake --build "$build" > "$build/build.log" || { tail -30 "$build/build.log" >&2; return 1; }
  stage=$(mktemp -d)
  cp -R "$build/eu4cp_localisation" LICENSE THIRD_PARTY_NOTICES.txt "$stage/"
  echo "$VERSION" > "$stage/eu4cp_version.txt"
  # "<platform> <sha256> <label>" of every game build the patch knows
  tr '\n' ' ' < <(grep -v '^//' src/game/KnownBuilds.inc) |
    grep -oE 'EU4CP_KNOWN_BUILD\([^)]*\([^)]*\)[^)]*\)' |
    sed -E 's/^[^"]*"([^"]*)", *"([^"]*)", *"[^"]*", *"([^"]*)".*/\1 \2 \3/' > "$stage/known_builds.txt"
  if [ "$1" = linux ]; then
    cp "$build/libeu4cp.so" "$build/loader/libpops_api.so" "$stage/"
    strip --strip-unneeded "$stage/libeu4cp.so" "$stage/libpops_api.so"
    tar -C "$stage" --owner=0 --group=0 --sort=name -czf "$DIST/eu4cp-linux-x86_64.tar.gz" .
  else
    cp "$build/version.dll" "$stage/"
    x86_64-w64-mingw32-strip --strip-unneeded "$stage/version.dll"
    rm -f "$DIST/eu4cp-windows-x86_64.zip"
    python3 -c 'import shutil, sys; shutil.make_archive(sys.argv[2] + "/eu4cp-windows-x86_64", "zip", sys.argv[1])' "$stage" "$DIST"
  fi
  rm -rf "$stage"
}

pids=()
for platform in "$@"; do package "$platform" & pids+=($!); done
for pid in "${pids[@]}"; do wait "$pid"; done
(cd "$DIST" && rm -f SHA256SUMS && sha256sum -- eu4cp-* > SHA256SUMS && cat SHA256SUMS)
