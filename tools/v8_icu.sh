#!/bin/sh
# Unicode's ICU 78 common data, with the pinned GitHub release digest.
# https://github.com/unicode-org/icu/releases/expanded_assets/release-78.3
set -eu
sha=982619632b78887f1895b063e96e8c3cc7f99283337c8abbd05aa71635de613c
file=icu4c-78.3-data-bin-l.zip
mkdir -p build/deps/v8/icu
cd build/deps/v8/icu
tmp=$(mktemp -d .fetch.XXXXXXXX)
trap 'rm -f "$tmp/archive" "$tmp/icudata" "$tmp/payload.o" "$tmp/icu.o"; rmdir "$tmp"' EXIT
if [ ! -f "$file" ]; then
  curl --proto '=https' --proto-redir '=https' --fail --silent --show-error --location \
    --connect-timeout 15 --max-time 90 --max-filesize 14000000 \
    "https://github.com/unicode-org/icu/releases/download/release-78.3/$file" -o "$tmp/archive"
  printf '%s  %s\n' "$sha" "$tmp/archive" | sha256sum -c -
  mv "$tmp/archive" "$file"
else
  printf '%s  %s\n' "$sha" "$file" | sha256sum -c -
fi
unzip -p "$file" icudt78l.dat > "$tmp/icudata"
test -s "$tmp/icudata"
(
  cd "$tmp"
  ld -r -b binary icudata -o payload.o
  objcopy --set-section-alignment .data=16 \
    --rename-section .data=.rodata,alloc,load,readonly,data,contents payload.o icu.o
)
mv "$tmp/icu.o" icu.o
