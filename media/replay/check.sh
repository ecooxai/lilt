#!/bin/sh
# Run through tests/monitor.py from the project root. No display or device.
set -eu
ulimit -c 0
d=$(mktemp -d "$PWD/tmp/mse-progress-replay-XXXXXX")
export TMPDIR="$d"
tracks="tmp/dual-${d##*/}"
sh media/dual/fixtures.sh "$tracks"
sh media/mse/fixtures.sh "tmp/${d##*/}"
sh media/incremental/build.sh "tmp/${d##*/}/lilt-progress"
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror "$@" \
    media/replay/test.c media/replay/replay.c media/splitprogress/split.c \
    media/incremental/progress.c media/incremental/presenter.c media/mse/mse.c \
    $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/check"
timeout 40 "$d/check" "$d" "$PWD/$tracks"
