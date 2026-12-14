#!/bin/sh
# Invoke from the repository root through tests/monitor.py. No shared outputs.
set -eu
ulimit -c 0
d=$(mktemp -d "$PWD/tmp/dual-timing.XXXXXX")
export TMPDIR="$d" SDL_AUDIODRIVER=dummy
rel="tmp/${d##*/}"
echo "Fixture workspace: $d"
sh media/dual/fixtures.sh "$rel"
sh media/dual/build.sh "$rel/lilt-dual"
cp build/lilt-media "$d/lilt-media"
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror -DLILT_MEDIA_ISOLATED "$@" \
    media/dual/timing.c media/dual/dual.c media/inline_video.c \
    $(pkg-config --cflags --libs gio-2.0) -ldl -o "$d/check"
cd "$d"
./check
