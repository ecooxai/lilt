#!/bin/sh
# Called from the project root inside tests/monitor.py. No external inputs.
set -eu
case "$1" in tmp/mse-*) ;; *) exit 2;; esac
dir=$1
mkdir -p "$dir"
export TMPDIR="$PWD/$dir"
make_segments() {
    ffmpeg -v error -nostdin -filter_complex_threads 1 -filter_threads 1 \
        -f lavfi -i color=red:s=96x64:r=24:d=1 \
        -f lavfi -i color=blue:s=96x64:r=24:d=1 \
        -f lavfi -i sine=frequency=450:duration=2:sample_rate=48000 \
        -filter_complex '[0:v][1:v]concat=n=2:v=1:a=0[v]' \
        -map '[v]' -map 2:a -af "volume=0:enable='gte(t,1)'" \
        -g 12 -threads:v 1 -threads:a 1 "$@"
}
make_segments -c:v libx264 -profile:v baseline -bf 0 -c:a aac \
    -movflags +frag_keyframe+empty_moov+default_base_moof "$dir/segments.mp4"
make_segments -c:v libvpx-vp9 -deadline realtime -c:a libopus \
    -cluster_time_limit 500 -live 1 "$dir/segments.webm"
wc -c "$dir"/segments.*
