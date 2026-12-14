#!/bin/sh
set -eu
export NO_AT_BRIDGE=1
ulimit -c 0
cd "$(dirname "$0")/../.."
mkdir -p build
export TMPDIR="$PWD/build"
cc -std=c11 -O1 -g -Wall -Wextra -Werror "$@" \
    media/tests/test_media.c media/source.c media/clip.c media/grant.c $(pkg-config --cflags --libs gtk+-3.0) -o build/test-media
./build/test-media
