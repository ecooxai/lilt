#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
export NO_AT_BRIDGE=1
export SDL_AUDIODRIVER=dummy
mkdir -p build/media-player
cc -DLILT_REQUIRE_DUMMY -std=c11 -O1 -g -Wall -Wextra -Werror "$@" \
    media/tests/test_player.c media/player.c $(pkg-config --cflags --libs gtk+-3.0) \
    -o build/test-player
make_clip() {
    ffmpeg -hide_banner -v error -nostdin -y \
        -f lavfi -i "color=red:s=96x64:d=0.5:r=24" \
        -f lavfi -i "color=blue:s=96x64:d=4:r=24" \
        -f lavfi -i "color=lime:s=96x64:d=1.5:r=24" \
        -filter_complex "[0:v][1:v][2:v]concat=n=3:v=1:a=0[v]" \
        -map '[v]' -threads 1 "$@"
}
make_clip -c:v libx264 -movflags +faststart build/media-player/fixture.mp4
make_clip -c:v libvpx-vp9 build/media-player/fixture.webm
./build/test-player
