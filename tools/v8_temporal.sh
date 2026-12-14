#!/bin/sh
# The upstream prebuilt V8 release imports the C API used by JS Temporal.
# Its matching package is pinned by Deno v158.1.0 Cargo.lock.
# The package is a third-party build dependency. Lilt is C11.
set -eu
v=0.2.3
sha=8a2a1f001e756a9f5f2d175a9965c4c0b3a054f09f30de3a75ab49765f2deb36
dir=temporal_capi-$v
mkdir -p build/deps/v8/temporal
cd build/deps/v8/temporal
if [ ! -f "$dir.crate" ]; then
  curl --proto '=https' --proto-redir '=https' --fail --silent --show-error --location \
    --connect-timeout 15 --max-time 50 --max-filesize 2048000 \
    "https://static.crates.io/crates/temporal_capi/$dir.crate" -o "$dir.partial"
  mv "$dir.partial" "$dir.crate"
fi
printf '%s  %s\n' "$sha" "$dir.crate" | sha256sum -c -
tar xfz "$dir.crate" --no-same-owner --no-same-permissions
cd "$dir"
export CARGO_PROFILE_RELEASE_STRIP=debuginfo
cargo rustc --locked --release -j 5 --features zoneinfo64,num-traits/std --crate-type staticlib
cp target/release/libtemporal_capi.a ../
