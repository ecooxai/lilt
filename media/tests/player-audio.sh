#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
export NO_AT_BRIDGE=1 SDL_AUDIODRIVER=dummy
mkdir -p build/media-player
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror "$@" \
    media/tests/test_player_audio.c $(pkg-config --cflags --libs gtk+-3.0) \
    -o build/test-player-audio
ffmpeg -v error -nostdin -y -filter_threads 1 \
    -f lavfi -i 'testsrc2=s=96x64:d=6:r=24' \
    -f lavfi -i 'sine=f=550:d=6:r=24000' \
    -af "volume=0:enable='between(t,0.5,4.5)'" \
    -c:v libx264 -threads:v 1 -movflags +faststart \
    -c:a aac -threads:a 1 build/media-player/audio-marker.mp4
./build/test-player-audio
