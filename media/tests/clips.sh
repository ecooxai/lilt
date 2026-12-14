#!/bin/sh
# Synthetic inputs only; the GTK test reads pixels from its own private window.
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
mkdir -p tmp
work=$(mktemp -d "$PWD/tmp/lilt-clips.XXXXXX")
export TMPDIR="$work" LILT_CLIP_FIXTURES="$work" NO_AT_BRIDGE=1
echo "Synthetic fixture: $work"
cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror "$@" \
    media/tests/test_clips.c media/source.c media/clip.c media/grant.c \
    $(pkg-config --cflags --libs gtk+-3.0) -o "$work/test"
ff() {
    ffmpeg -nostdin -loglevel error -threads 1 -filter_threads 1 -filter_complex_threads 1 "$@"
}
# Make a trailing-moov MP4 with more than FFmpeg's usual 32 KiB probe buffer.
ff -f lavfi -i "testsrc2=size=320x180:r=30:d=1,drawbox=x=120:y=60:w=80:h=60:c=red:t=fill,drawbox=x=120:y=60:w=80:h=60:c=blue:t=fill:enable='gte(t,0.5)'" \
   -f lavfi -i "sine=frequency=440:duration=0.5:sample_rate=48000,apad=whole_dur=1" \
   -c:v mpeg4 -q:v 3 -threads 1 -c:a aac "$work/colors.mp4"
test "$(wc -c < "$work/colors.mp4")" -gt 32768
ff -i "$work/colors.mp4" -c:v libvpx -deadline realtime -threads 1 \
   -c:a libopus "$work/colors.webm"
ff -i "$work/colors.mp4" -vn -c:a copy "$work/tone.m4a" \
   -vn -c:a libmp3lame "$work/tone.mp3" -vn -c:a libvorbis "$work/tone.ogg" \
   -vn -c:a flac "$work/tone.flac"
ff -f lavfi -i color=white:s=80x80:d=9:r=4 -threads 1 -c:v mpeg4 "$work/long.mp4"
ff -f lavfi -i sine=frequency=660:duration=9 -threads 1 -c:a flac "$work/long.flac"
"$work/test"
