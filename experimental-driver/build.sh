#!/bin/sh
# Build the experimental driver from its corresponding GPL source archive.
set -eu
cd "$(dirname "$0")"
KVER=7.3.4+deb13-amd64
ARCHIVE=8821au-corresponding-source.zip
EXPECTED=06cad75fede238bf5d52b1bda2a02438a501d1417d8bfa9399bba716a911c4e0
printf '%s  %s\n' "$EXPECTED" "$ARCHIVE" | sha256sum -c -
[ -d "/usr/src/linux-headers-$KVER" ] || { echo "Install matching kernel headers first" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
unzip -q "$ARCHIVE" -d "$work"
make -C "$work/8821au-20210708-main" -j "${JOBS:-2}" KSRC="/usr/src/linux-headers-$KVER" KVER="$KVER" ARCH=x86_64 CC=x86_64-linux-gnu-gcc-14
strip --strip-debug "$work/8821au-20210708-main/8821au.ko"
cp "$work/8821au-20210708-main/8821au.ko" 8821au.ko
echo "Built 8821au.ko; scripts/build.py will validate its ABI and USB alias."
