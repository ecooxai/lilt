#!/bin/sh
# Offline only. Build under build/gpu; no linker/runtime changes to Lilt itself.
set -eu
[ "$(uname -s -m)" = "Linux x86_64" ] || exit 77
umask 077
archive=tmp/gpu/wgpu-linux-x86_64-release.zip
[ -r "$archive" ] || { echo "Run sh gpu/fetch.sh first" >&2; exit 77; }
sh gpu/fetch.sh --offline
mkdir -p build/gpu
d=$(mktemp -d build/gpu/stage.XXXXXX)
trap 'rm -rf "$d"' EXIT
unzip -q "$archive" include/webgpu/wgpu.h include/webgpu/webgpu.h lib/libwgpu_native.so \
  wgpu-native-meta/wgpu-native-git-tag -d "$d"
[ "$(cat "$d/wgpu-native-meta/wgpu-native-git-tag")" = v29.0.1.1 ]
${CC:-cc} -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 -isystem "$d/include" \
  gpu/gpu.c gpu/probe.c -L"$d/lib" -lwgpu_native -Wl,-z,relro,-z,now,-rpath,'$ORIGIN' \
  -o "$d/lilt-gpu"
${CC:-cc} -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 -isystem "$d/include" \
  gpu/gpu.c gpu/worker.c -L"$d/lib" -lwgpu_native -Wl,-z,relro,-z,now,-rpath,'$ORIGIN' \
  -o "$d/lilt-gpu-worker"
${CC:-cc} -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -c gpu/host.c -o "$d/host.o"
mv "$d/lib/libwgpu_native.so" build/gpu/
mv "$d/host.o" "$d/lilt-gpu" "$d/lilt-gpu-worker" build/gpu/
