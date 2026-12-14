#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
export SDL_AUDIODRIVER=dummy
mkdir -p tmp
dir=$(mktemp -d "$PWD/tmp/inline-av.XXXXXX")
echo "Private synthetic clips: $dir"
sources="media/mse/mse.c"
for flag in "$@"; do
    if [ "$flag" = -DLILT_MEDIA_ISOLATED ]; then
        sources="$sources media/incremental/progress.c media/incremental/presenter.c media/splitprogress/split.c media/replay/replay.c"
        cp build/lilt-media "$dir/lilt-media"
    fi
done
cc -std=c11 -g -O1 -Wall -Wextra -Wpedantic -Werror -I. "$@" \
    media/tests/test_stream_audio.c media/inline_video.c $sources \
    $(pkg-config --cflags --libs gio-2.0 cairo) -lm -o "$dir/test-stream"
cd "$dir"
export TMPDIR="$dir"
ffmpeg -nostdin -v error -filter_complex_threads 1 \
    -f lavfi -i 'color=red:s=96x64:r=24:d=0.5' \
    -f lavfi -i 'color=blue:s=96x64:r=24:d=1' \
    -f lavfi -i 'color=lime:s=96x64:r=24:d=0.5' \
    -f lavfi -i 'sine=f=440:d=2:r=24000' \
    -filter_complex '[0:v][1:v][2:v]concat=n=3:v=1:a=0[v]' \
    -map '[v]' -map 3:a -af "volume=0:enable='between(t,0.5,1.5)'" \
    -c:v libx264 -threads:v 1 -movflags +faststart -c:a aac -threads:a 1 av.mp4
ffmpeg -v error -nostdin -i av.mp4 -map 0:v:0 -c:v copy -movflags +faststart video.mp4
./test-stream
