#!/bin/sh
# Invoke via tests/monitor.py from the repository root. Synthetic files only.
set -eu
ulimit -c 0
dir=$(mktemp -d tmp/mse-timeline.XXXXXX)
dual=$(mktemp -d tmp/dual-timeline.XXXXXX)
export TMPDIR="$PWD/$dir"
sh media/mse/fixtures.sh "$dir"
sh media/dual/fixtures.sh "$dual"
cc -std=c11 -O2 -g -Wextra -Wall -Wpedantic -Werror "$@" \
   media/timeline/timeline.c media/timeline/test.c media/mse/mse.c \
   $(pkg-config --cflags --libs gio-2.0) -o "$dir/test-timeline"
mv "$dual"/video.* "$dual"/audio.* "$dir"
rmdir "$dual"
cd "$dir"
for kind in v a; do
    case "$kind" in v) which=video;; a) which=audio;; esac
    for file in segments.*mp4 segments.*webm "$which".mp4 "$which".webm; do
        ffprobe -v error -select_streams "$kind:0" -show_entries packet=pts \
                -of default=nw=1 "$file" > "$file.$kind.pts"
    done
done
./test-timeline
