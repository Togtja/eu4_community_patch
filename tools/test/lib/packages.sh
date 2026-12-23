# Packages of made-up versions, and the companion mod carrying one, for the tests of installing and updating. They take
# updates signed with a throwaway key that is made here, not with the author's. Source it in the repository's folder.
# shellcheck shell=bash
TEST_KEY="$PWD/build-release/test_update_key.pem"
if [ ! -f "$TEST_KEY" ]; then mkdir -p build-release; openssl genpkey -algorithm ed25519 -out "$TEST_KEY"; fi
EU4CP_TEST_UPDATE_KEY=$(openssl pkey -in "$TEST_KEY" -pubout -outform DER | tail -c 32 | od -An -v -tx1 | tr -d ' \n')
export EU4CP_TEST_UPDATE_KEY

test_packages() { # linux|windows, folder, version...: FOLDER/VERSION/ gets the package, if what it has is not up to date
  local platform=$1 folder=$2 version file
  shift 2
  for version in "$@"; do
    file="$folder/$version/eu4cp-linux-x86_64.tar.gz"
    [ "$platform" = linux ] || file="$folder/$version/eu4cp-windows-x86_64.zip"
    [ ! -f "$file" ] || [ -n "$(find src localisation gfx cmake CMakeLists.txt "$TEST_KEY" -newer "$file" -print -quit)" ] || continue
    DIST="$folder/$version" EU4CP_TEST_VERSION="$version" tools/release/package.sh "$platform" > /dev/null || return
  done
}
test_mod() { # folder with the package, folder to write the mod into
  DIST="$1" EU4CP_UPDATE_KEY_FILE="$TEST_KEY" tools/release/package_mod.sh "$2" > /dev/null
}
