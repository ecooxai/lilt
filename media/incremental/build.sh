#!/bin/sh
# Same offline, verified header and system library baseline as lilt-media.
set -eu
PATH=/usr/bin:/bin
LC_ALL=C
export PATH LC_ALL
unset CDPATH C_INCLUDE_PATH CPATH LIBRARY_PATH COMPILER_PATH GCC_EXEC_PREFIX
root=$(cd "$(dirname "$0")/../.." && pwd -P)
cd "$root"
sh media/decoder/build.sh --available
case "${1:-}" in
   --available) exit 0;;
   build/lilt-progress|tmp/mse-progress-*/lilt-progress) ;;
   *) exit 2;;
esac
case "$1" in *..*) exit 2;; esac
test -d "$(dirname "$1")"
/usr/bin/cc -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror -fstack-protector-strong \
    -fPIE -pie -Wl,-z,now,-z,relro,-z,noexecstack \
    -isystem "$root/tmp/lilt-av-headers/x86_64-linux-gnu" \
    media/incremental/worker.c -l:libavformat.so.58 -l:libavcodec.so.58 -l:libavutil.so.56 \
    -l:libswscale.so.5 -l:libswresample.so.3 -o "$1"
