#!/bin/sh
# Optional Ubuntu 22.04/amd64 CI fixture. Never installs or selects a system ICD.
set -eu
[ "$(uname -s -m)" = "Linux x86_64" ] || exit 77
umask 077
mkdir -p tmp/gpu build/gpu
pkg=mesa-vulkan-drivers_23.2.1-1ubuntu3.1~22.04.4_amd64.deb
sha=f863c419ffafef9a83bfb8c67363f0798ea39e11da7c12766613e493dd643ca8
if [ ! -r "tmp/gpu/$pkg" ]; then
  curl -qfsSL --max-time 80 --max-filesize 11000000 --proto '=https' \
    "https://archive.ubuntu.com/ubuntu/pool/main/m/mesa/$pkg" -o "tmp/gpu/$pkg"
fi
echo "$sha  tmp/gpu/$pkg" | sha256sum -c -
mkdir -p build/gpu/lavapipe
dpkg-deb --fsys-tarfile "tmp/gpu/$pkg" | tar --no-same-owner -x -C build/gpu/lavapipe \
  ./usr/lib/x86_64-linux-gnu/libvulkan_lvp.so ./usr/share/vulkan/icd.d/lvp_icd.x86_64.json \
  ./usr/share/doc/mesa-vulkan-drivers/copyright
cd build/gpu/lavapipe
sed 's|/usr/lib/x86_64-linux-gnu/|./usr/lib/x86_64-linux-gnu/|' \
  usr/share/vulkan/icd.d/lvp_icd.x86_64.json > lvp.json
grep -F '"./usr/lib/x86_64-linux-gnu/libvulkan_lvp.so"' lvp.json >/dev/null
