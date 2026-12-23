#!/bin/bash
# Releases a new version, start to end: the version number and tag, the packages on GitHub (built and published there by
# .github/workflows/release.yml) and the signed companion mod on the Steam Workshop.
#
#   tools/release/release.sh 0.2.0 ["change note for the Workshop"]
#
# It shows what it is going to push and asks first. Later it asks for the password of the signing key, and steamcmd for
# the Steam login if it does not remember it. If something fails, run it again: it goes on where it stopped.
set -euo pipefail
cd "$(dirname "$0")/../.."
VERSION=${1:?the new version, such as 0.2.0} NOTE=${2:-} REPO=Togtja/eu4_community_patch
TAG="v$VERSION" CONFIG="$HOME/.config/eu4cp"
die() { echo "$*" >&2; exit 1; }
[[ $VERSION =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "not a version number: $VERSION"
for tool in curl gh openssl python3 rsvg-convert steamcmd; do command -v "$tool" > /dev/null || die "$tool is not installed"; done
[ "$(git branch --show-current)" = main ] || die "not on the branch main"
[ -z "$(git status --porcelain)" ] || die "there are changes that are not committed"
[ -f "${EU4CP_UPDATE_KEY_FILE:-$CONFIG/update_key.pem}" ] || die "the signing key is not there"
if [ ! -s "$CONFIG/steam_login" ]; then
  read -rp "Steam login name (not the profile name): " login
  mkdir -p "$CONFIG" && echo "$login" > "$CONFIG/steam_login"
fi
git fetch -q --tags origin main
git merge-base --is-ancestor origin/main HEAD || die "GitHub has commits that are not here: git pull first"

if ! git ls-remote --exit-code --tags origin "refs/tags/$TAG" > /dev/null; then
  newest=$(git tag -l 'v[0-9]*' | sort -V | tail -1)
  [ "$(printf '%s\n' "$newest" "$TAG" | sort -V | tail -1)" = "$TAG" ] || die "$newest is newer than $TAG"
  FILES=(CMakeLists.txt mod/descriptor.mod mod/eu4cp/release.txt)
  trap 'git checkout -q -- "${FILES[@]}"' EXIT
  sed -i "s/^project(eu4cp VERSION [0-9.]* /project(eu4cp VERSION $VERSION /" CMakeLists.txt
  sed -i "s/^version=.*/version=\"$VERSION\"/" mod/descriptor.mod
  echo "version = $VERSION" > mod/eu4cp/release.txt
  echo "Building and testing $VERSION"
  mkdir -p build
  { cmake -S . -B build -G Ninja && cmake --build build; } > build/release.log 2>&1 || die "the build failed: build/release.log"
  ./build/eu4cp_tests > build/release.log 2>&1 || die "the tests failed: build/release.log"
  echo "These commits are not on GitHub yet:"
  git log --oneline origin/main..HEAD | sed 's/^/  /'
  read -rp "Push them, and release $TAG for everybody? [y/N] " answer
  [[ $answer = [yY]* ]] || die "nothing was pushed"
  git diff --quiet || git commit -q -m "Version $VERSION" -- "${FILES[@]}"
  trap - EXIT
  git tag -f "$TAG" > /dev/null
  git push -q --atomic origin main "refs/tags/$TAG"
fi

WORK=$(mktemp -d) && [ -d "$WORK" ] || exit 1
trap 'rm -rf "${WORK:?}"' EXIT
URL="https://github.com/$REPO/releases/download/$TAG"
echo "Waiting for GitHub to build and publish $TAG (about four minutes)"
for ((i = 0; ; i++)); do
  ! curl -fsL -o "$WORK/SHA256SUMS" "$URL/SHA256SUMS" || break
  if ((i % 4 == 3)); then # not each time: GitHub allows 60 such questions an hour
    result=$(curl -fsS "https://api.github.com/repos/$REPO/actions/runs?branch=$TAG&per_page=1" |
      python3 -c 'import json, sys; print(*[r["conclusion"] for r in json.load(sys.stdin)["workflow_runs"]])' || true)
    [[ $result != *failure* && $result != *cancelled* ]] || die "it failed: https://github.com/$REPO/actions (once that is fixed, release the next number)"
  fi
  ((i < 60)) || die "still not there: https://github.com/$REPO/actions"
  sleep 15
done
for file in eu4cp-linux-x86_64.tar.gz eu4cp-windows-x86_64.zip; do
  curl -fsSL -o "$WORK/$file" "$URL/$file"
  # Only what the workflow built from this tag gets the author's signature.
  gh attestation verify "$WORK/$file" --repo "$REPO" --source-ref "refs/tags/$TAG" > "$WORK/log" 2>&1 ||
    { cat "$WORK/log" >&2; die "$file is not what the workflow built"; }
done
(cd "$WORK" && sha256sum -c --quiet SHA256SUMS)

printf '\a'
DIST="$WORK" tools/release/package_mod.sh "$WORK/mod"
tools/release/upload_mod.sh "$WORK/mod" "$(cat "$CONFIG/steam_login")" "$NOTE"
if ! git diff --quiet -- mod/descriptor.mod; then # the first upload: the item's number
  git commit -q -m "Companion mod: its number on the Workshop" -- mod/descriptor.mod
  git push -q origin main
fi
echo "Released: https://github.com/$REPO/releases/tag/$TAG"
