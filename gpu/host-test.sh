#!/bin/sh
set -eu
umask 077
unset DISPLAY WAYLAND_DISPLAY
ulimit -c 0
mkdir -p tmp/gpu
${CC:-cc} -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 \
  gpu/host-test.c build/gpu/host.o -o tmp/gpu/host-test
timeout -k 1 16 tmp/gpu/host-test "$PWD/build/gpu" "$@"
if [ -f build/gpu/lavapipe/lvp.json ]; then
    ${CC:-cc} -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 \
      gpu/wire-test.c -o tmp/gpu/wire-test
    timeout -k 1 12 tmp/gpu/wire-test "$PWD/build/gpu"
fi
