#!/bin/sh
# Run from the project root through tests/monitor.py. Uses no GUI, network,
# external media, camera, screen capture, microphone or audio device.
set -eu
ulimit -c 0
test -x build/lilt-media || { echo "Requires the isolated decoder." >&2; exit 1; }
dir=$(mktemp -d "$PWD/tmp/mse-check.XXXXXX")
echo "Fixture workspace: $dir"
export TMPDIR="$dir"
sh media/mse/fixtures.sh "tmp/${dir##*/}"
cp build/lilt-media "$dir/lilt-media"
cc -std=c11 -g -O1 -Wall -Wextra -Werror -Wpedantic -DLILT_MEDIA_ISOLATED "$@" \
   media/mse/mse.c media/mse/test.c media/inline_video.c \
   $(pkg-config --cflags --libs gio-2.0) -o "$dir/test-mse"
cd "$dir"
./test-mse
