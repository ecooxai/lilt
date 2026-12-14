#!/bin/sh
# Synthetic byte tracks only. Use from project root under tests/monitor.py.
set -eu
ulimit -c 0
d=$(mktemp -d "$PWD/tmp/mse-progress-split-XXXXXX")
export TMPDIR="$d"
store="tmp/dual-${d##*/}"
sh media/dual/fixtures.sh "$store"
sh media/incremental/build.sh "tmp/${d##*/}/lilt-progress"
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror "$@" \
    media/splitprogress/test.c media/splitprogress/split.c \
    media/incremental/progress.c media/incremental/presenter.c media/mse/mse.c \
    $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/check"
cd "$store"
timeout 25 "$d/check"
