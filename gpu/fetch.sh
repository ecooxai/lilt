#!/bin/sh
# Fetch only the pinned upstream archive; use a separate explicit build step.
set -eu
[ "$(uname -s -m)" = "Linux x86_64" ] || { echo "Linux x86_64 required" >&2; exit 77; }
umask 077
mkdir -p tmp/gpu
cd tmp/gpu
archive=wgpu-linux-x86_64-release.zip
digest=95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a
if [ ! -f "$archive" ]; then
  [ "${1:-}" != --offline ] || exit 77
  file=$(mktemp ./fetch.XXXXXX)
  trap 'rm -f "$file"' EXIT
  curl -qfsSL --max-time 100 --max-filesize 17000000 --proto '=https' \
    "https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/$archive" -o "$file"
  printf '%s  %s\n' "$digest" "$file" | sha256sum -c -
  mv "$file" "$archive"
fi
printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -
