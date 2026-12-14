#!/bin/sh
# Deno's browserless static V8 build + C ABI; no Deno
# runtime, Node.js or browser. Its separate Temporal dependency needs Cargo.
# Pin release digests; never follow "latest".
# https://github.com/denoland/rusty_v8/releases/expanded_assets/v158.1.0
set -eu
version=v158.1.0
target=$1
case "$target" in
  x86_64-unknown-linux-gnu) sha=c5182b69b5530da17d086a99deb595509af439cc26cc3612713087ebd75b7894;;
  aarch64-unknown-linux-gnu) sha=cba08428385cbcd7f62e0ebd47646a65656372d6e762356f7212cb0d5dfafbe7;;
  x86_64-apple-darwin) sha=7df8397d1e516232b0d773368c346f9d1e242bc6819a1304391d3e565708e603;;
  aarch64-apple-darwin) sha=f122dc10a7007ed2f7473c3f99abef18d728f78b12bbc110ebf3254bd5d21985;;
  *) printf >&2 'Unsupported V8 target: %s\n' "$target"; exit 2;;
esac
mkdir -p "build/deps/v8/$version/$target"
cd "build/deps/v8/$version/$target"
file=librusty_v8_release_$target.a.gz
url=https://github.com/denoland/rusty_v8/releases/download/$version/$file
tmp=$(mktemp -d .fetch.XXXXXXXX)
trap 'rm -f "$tmp/archive" "$tmp/v8.a"; rmdir "$tmp"' EXIT
verify() {
  if command -v sha256sum >/dev/null; then
    printf '%s  %s\n' "$sha" "$1" | sha256sum -c -
  else
    printf '%s  %s\n' "$sha" "$1" | shasum -a 256 -c -
  fi
}
if [ -f "$file" ]; then
  verify "$file"
else
  curl --proto '=https' --proto-redir '=https' --fail --silent --show-error --location \
    --connect-timeout 15 --max-filesize 48000000 --max-time 120 --retry 1 \
    --output "$tmp/archive" "$url"
  verify "$tmp/archive"
  mv "$tmp/archive" "$file"
fi
if [ "$#" -gt 1 ] && [ "$2" = "--archive-only" ]; then exit 0; fi
# A script update must reverify the pinned input; it need not rewrite a
# multi-hundred-MiB archive that already matches the exact decoded bytes.
if [ -f v8.a ] && [ ! -L v8.a ] && gzip -dc "$file" | cmp -s - v8.a; then
  touch v8.a
  printf 'V8 %s %s %s (verified existing archive)\n' "$version" "$target" "$sha"
  exit 0
fi
gzip -dc "$file" > "$tmp/v8.a"
mv "$tmp/v8.a" v8.a
printf 'V8 %s %s %s\n' "$version" "$target" "$sha"
