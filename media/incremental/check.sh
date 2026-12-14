#!/bin/sh
# Run only through tests/monitor.py from the repository root.
set -eu
ulimit -c 0
d=$(mktemp -d "$PWD/tmp/mse-progress-XXXXXX")
export TMPDIR="$d" SDL_AUDIODRIVER=dummy
echo "Private synthetic workspace: $d"
sh media/mse/fixtures.sh "tmp/${d##*/}"
ffmpeg -nostdin -v error -filter_threads 1 -f lavfi -i testsrc2=size=320x180:rate=24:duration=2 \
    -c:v libx264 -threads:v 1 -crf 10 -preset ultrafast -g 12 -bf 0 \
    -movflags +frag_keyframe+empty_moov+default_base_moof "$d/large.mp4"
# Build only the temporary helper and harness, not the shared browser.
sh media/incremental/build.sh "tmp/${d##*/}/lilt-progress"
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror "$@" \
    media/incremental/test.c media/mse/mse.c \
    $(pkg-config --cflags --libs gio-2.0 cairo) -ldl -o "$d/test"
# The first 1,024 samples of this AAC stream end exactly at t=0.
# Compare every post-trim sample and every picture against the stock
# command line on our own generated input. No output device is used.
ffmpeg -filter_threads 1 -v error -nostdin -y -f lavfi -i testsrc2=s=480x270:rate=24:duration=1 -f lavfi -i sine=frequency=392:sample_rate=48000:duration=1 -map 0:v:0 -map 1:a:0 -c:a aac -ac 1 -b:a 48k -pix_fmt yuv420p -c:v libx264 -threads 1 -g 6 -keyint_min 6 -sc_threshold 0 -profile:v baseline -level 3.0 -crf 24 -movflags +delay_moov+default_base_moof+frag_keyframe "$d/clock.mp4"
ffmpeg -v error -nostdin -y -copyts -i "$d/clock.mp4" -map 0:a:0 \
    -af 'atrim=start=0,aresample=24000' -ac 1 -threads 1 -c:a pcm_s16le -f s16le "$d/reference.pcm"
ffmpeg -v error -nostdin -y -i "$d/clock.mp4" -map 0:v:0 -an -sws_flags bilinear \
    -threads 1 -pix_fmt bgra -vsync 0 -f rawvideo "$d/reference.rgb"
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror "$@" \
    media/incremental/priming.c media/incremental/progress.c media/mse/mse.c \
    $(pkg-config --cflags --libs gio-2.0) -o "$d/priming"
cd "$d"
./priming
# Retain only the compact fixture; both reference files were created in
# our own newly allocated private directory.
rm -f -- reference.rgb reference.pcm
./test
