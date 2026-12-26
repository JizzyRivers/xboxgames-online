#!/bin/sh
# Builds in nxdk's docker image, on a copy. Out: out/NetplayTest.iso (xemu, or
# a disc) and out/default.xbe (a folder on the console's hard drive).
#   ./build.sh ABCD-EFGH-JKLM   instead makes out/auto.iso, which joins that
# room by itself (partner.c hosts it)
set -e
code=$(echo "$1" | tr -d -)
case "$code" in *[!2-9A-HJ-NP-Z]*) echo "not a code: $1" >&2; exit 2;; esac
cd "$(dirname "$0")"
mkdir -p out
docker run --rm --network none -e CODE="$code" -v "$(cd ../.. && pwd)":/netplay:ro -v "$PWD/out":/out xboxdev/nxdk:latest sh -ec '
  mkdir /work && cp -r /netplay/client /netplay/test /work
  eval "$("$NXDK_DIR/bin/activate" -s)"
  cd /work/test/xbox
  if [ -n "$CODE" ]; then
    sed -i "1i #define AUTO_JOIN \"$CODE\"" main.c
    make -j4 && cp NetplayTest.iso /out/auto.iso
  else
    make -j4 && cp NetplayTest.iso bin/default.xbe /out
  fi
  chown '"$(id -u):$(id -g)"' /out/*'
ls -l out
