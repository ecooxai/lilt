#!/bin/sh
# Invoke via tests/monitor.py at project root. Never modify the checkout.
set -eu
ulimit -c 0
PATH=/usr/bin:/bin
export PATH
unset CDPATH C_INCLUDE_PATH CPATH LIBRARY_PATH COMPILER_PATH GCC_EXEC_PREFIX
sh media/decoder/build.sh --available
d=$(mktemp -d tmp/dual-codec-vorbis-XXXXXX)
export TMPDIR="$PWD/$d"
echo "Test directory: $d"
sh media/codec_probe/fixtures.sh "$d"
cp build/lilt-dual build/lilt-media build/lilt-progress "$d/"
m=media
cc -std=c11 -O1 -g -Wextra -Wall -Wpedantic -Werror -DLILT_MEDIA_ISOLATED "$@" \
    "$m/vorbis/test.c" "$m/replay/replay.c" "$m/splitprogress/split.c" \
    "$m/incremental/progress.c" "$m/incremental/presenter.c" "$m/mse/mse.c" \
    "$m/timeline/timeline.c" "$m/dual/dual.c" "$m/inline_video.c" \
    $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/verify"
cd "$d"
timeout 25 ./verify
