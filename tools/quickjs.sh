#!/bin/sh
# Optional C runtime. Download one pinned archive; only compile the JS core.
set -eu
version=2026-06-04
sha=b376e839b322978313d929fd20663b11ba58b75df5a46c126dd19ea2fa70ad2a
archive=quickjs-$version.tar.xz
mkdir -p build/deps
cd build/deps
if [ ! -f "$archive" ]; then
    curl --proto '=https' -fsS --max-filesize 5000000 --max-time 55 "https://bellard.org/quickjs/$archive" -o "$archive"
fi
if command -v sha256sum >/dev/null; then
    printf '%s  %s\n' "$sha" "$archive" | sha256sum -c -
else
    printf '%s  %s\n' "$sha" "$archive" | shasum -a 256 -c -
fi
tar -xf "$archive" --no-same-owner --no-same-permissions
cd "quickjs-$version"
for unit in quickjs libregexp libunicode dtoa cutils; do
    "${CC:-cc}" -D_GNU_SOURCE -DCONFIG_VERSION="\"$version\"" -std=gnu11 -fno-strict-aliasing -fwrapv -O2 -c "$unit.c" -o "$unit.o"
done
ar rcs ../libqjs-core.a quickjs.o libregexp.o libunicode.o dtoa.o cutils.o
cp quickjs.h quickjs-libc.h ../
cp LICENSE ../LICENSE.quickjs

