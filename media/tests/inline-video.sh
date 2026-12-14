#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
mkdir -p build/media-inline
for flag in "$@"; do
    if [ "$flag" = -DLILT_MEDIA_ISOLATED ]; then
        cp build/lilt-media build/media-inline/lilt-media
    fi
done
cc -std=c11 -g -O1 -Wall -Wextra -Wpedantic -Werror "$@" \
    media/tests/test_inline_video.c media/inline_video.c \
    $(pkg-config --cflags --libs gio-2.0) -o build/media-inline/test-inline
clip() {
    ffmpeg -nostdin -v error -y -filter_complex_threads 1 \
        -f lavfi -i 'color=red:s=96x64:r=24:d=1' \
        -f lavfi -i 'color=blue:s=96x64:r=24:d=1' \
        -filter_complex '[0:v][1:v]concat=n=2:v=1:a=0[v]' -map '[v]' \
        -threads 1 "$@"
}
clip -c:v libx264 -movflags +faststart build/media-inline/fixture.mp4
clip -c:v libvpx-vp9 build/media-inline/fixture.webm
./build/media-inline/test-inline
