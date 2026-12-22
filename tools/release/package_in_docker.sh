#!/bin/bash
# Builds dist/eu4cp-linux-x86_64.tar.gz as releases do: in an old system (Dockerfile), and fails if the result needs a
# newer glibc than that system's. The first run takes some minutes, to make the image.
set -euo pipefail
cd "$(dirname "$0")/../.."
docker build -q -t eu4cp-release tools/release > /dev/null
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src eu4cp-release bash -ec '
  rm -rf build-release/linux # may be from another system
  tools/release/package.sh linux
  newest=$(objdump -T build-release/linux/libeu4cp.so build-release/linux/loader/libpops_api.so | grep -oE "GLIBC_2\.[0-9]+" | sort -Vu | tail -1)
  echo "needs $newest"
  [ "${newest#GLIBC_2.}" -le 31 ]'
