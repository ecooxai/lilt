#!/bin/sh
# From project root via tests/monitor.py; copies, never rebuilds, active helpers.
set -eu
ulimit -c 0
d=$(mktemp -d tmp/dual-codec-XXXXXX)
export TMPDIR="$PWD/$d"
sh media/codec_probe/fixtures.sh "$d"
cp build/lilt-dual build/lilt-progress build/lilt-media "$d/"
sha256sum "$d"/lilt-*
cc -std=c11 -O1 -g -Wextra -Wall -Wpedantic -Werror -DLILT_MEDIA_ISOLATED "$@" \
    media/codec_probe/probe.c media/dual/dual.c media/mse/mse.c media/inline_video.c \
    media/splitprogress/split.c media/incremental/progress.c media/incremental/presenter.c \
    $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/probe"
cd "$d"
timeout 30 ./probe
