#!/bin/sh
# Run only through tests/monitor.py from the repository root.
set -eu
ulimit -c 0
d=$(mktemp -d "$PWD/tmp/mse-progress-XXXXXX")
export TMPDIR="$d"
echo "Private synthetic workspace: $d"
sh media/mse/fixtures.sh "tmp/${d##*/}"
ffmpeg -nostdin -v error -filter_threads 1 -f lavfi -i testsrc2=size=320x180:rate=24:duration=2 \
    -c:v libx264 -threads:v 1 -crf 10 -preset ultrafast -g 12 -bf 0 \
    -movflags +frag_keyframe+empty_moov+default_base_moof "$d/large.mp4"
# Build only the temporary helper and harness, not the shared browser.
sh media/incremental/build.sh "tmp/${d##*/}/lilt-progress"
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror "$@" \
    media/incremental/presenter_test.c media/incremental/presenter.c \
    media/incremental/progress.c media/mse/mse.c \
    $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/test"
cd "$d"
timeout 20 ./test
