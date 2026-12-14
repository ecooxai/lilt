#!/bin/sh
# Generated independently, not extracted from a multiplexed file.
set -eu
case "$1" in tmp/dual-*) ;; *) exit 2;; esac
dir=$1
mkdir -p "$dir"
export TMPDIR="$PWD/$dir"
video() {
    ffmpeg -nostdin -v error -filter_complex_threads 1 -filter_threads 1 \
        -f lavfi -i color=red:s=96x64:r=24:d=1 -f lavfi -i color=blue:s=96x64:r=24:d=1 \
        -filter_complex '[0:v][1:v]concat=n=2:v=1:a=0[v]' -map '[v]' \
        -an -threads 1 -g 12 "$@"
}
audio() {
    ffmpeg -nostdin -v error -filter_complex_threads 1 -filter_threads 1 \
        -f lavfi -i sine=frequency=450:duration=2:sample_rate=48000 \
        -af "volume=0:enable='gte(t,1)'" -vn -threads 1 "$@"
}
video -c:v libx264 -profile:v baseline -bf 0 -movflags +frag_keyframe+empty_moov+default_base_moof "$dir/video.mp4"
audio -c:a aac -frag_duration 500000 -movflags +empty_moov+default_base_moof "$dir/audio.mp4"
video -c:v libvpx-vp9 -deadline realtime -cluster_time_limit 500 -live 1 "$dir/video.webm"
audio -c:a libopus -cluster_time_limit 500 -live 1 "$dir/audio.webm"
wc -c "$dir"/audio.* "$dir"/video.*
