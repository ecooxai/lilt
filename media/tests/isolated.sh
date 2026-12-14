#!/bin/sh
# Linux only. Pass the same flags to the existing media test entry points;
# this dedicated gate additionally observes worker state and cleanup.
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
test -x build/lilt-media || { echo "Build build/lilt-media first" >&2; exit 1; }
sh media/tests/inline-video.sh -DLILT_MEDIA_ISOLATED "$@"
cc -std=c11 -g -O1 -Wall -Wextra -Wpedantic -Werror "$@" \
   media/tests/test_isolation.c $(pkg-config --cflags --libs gio-2.0) \
   -o build/media-inline/test-isolation
./build/media-inline/test-isolation
sh media/tests/stream-audio.sh -DLILT_MEDIA_ISOLATED "$@"
