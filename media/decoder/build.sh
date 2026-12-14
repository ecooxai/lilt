#!/bin/sh
# Offline Ubuntu build. Resolve files from this script, not the invoking test's
# directory, environment overrides, user prefix or arbitrary pkg-config files.
set -eu
PATH=/usr/bin:/bin
LC_ALL=C
export PATH LC_ALL
unset CDPATH C_INCLUDE_PATH CPATH LIBRARY_PATH COMPILER_PATH GCC_EXEC_PREFIX
test "$(uname -s)" = Linux || exit 1
test "$(uname -m)" = x86_64 || exit 1
test -x /usr/bin/cc && test -x /usr/bin/dpkg-query || exit 1
test -r /usr/include/linux/seccomp.h && test -r /usr/include/linux/filter.h || exit 1
test "$#" = 1 || exit 2
root=$(cd "$(dirname "$0")/../.." && pwd -P)
cd "$root"
triplet=$(/usr/bin/cc -print-multiarch)
test "$triplet" = x86_64-linux-gnu || exit 1
version=7:4.4.2-0ubuntu0.22.04.1
for pkg in libavformat58 libavcodec58 libavutil56 libswscale5 libswresample3; do
    test "$(dpkg-query -W -f='${Version}' "$pkg" 2>/dev/null)" = "$version" || exit 1
done
inc="$root/tmp/lilt-av-headers/$triplet"
test -d "$inc" && test "$(cd "$inc" && pwd -P)" = "$inc" || exit 1
test -z "$(find "$inc" ! -type d ! -type f -print -quit)" || exit 1
digest=$(cd "$inc" && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum)
test "${digest%% *}" = 92bd75107e25be47d54f471577e55296541e40ae5d2adb2ef1bae06faea685cc || exit 1
test "$1" != --available || exit 0
test "$1" = build/lilt-media || exit 2
mkdir -p build
/usr/bin/cc -std=c11 -O2 -g -Wall -Wextra -Wpedantic -fstack-protector-strong \
   -fPIE -pie -Wl,-z,now,-z,relro,-z,noexecstack -isystem "$inc" \
   media/decoder/main.c -l:libavformat.so.58 -l:libavcodec.so.58 \
   -l:libavutil.so.56 -l:libswscale.so.5 -l:libswresample.so.3 -o "$1"
