#!/bin/sh
# Synthetic same-origin files only; never opens a URL, input device or sink.
set -eu
case "$1" in tmp/dual-codec-*) ;; *) exit 2;; esac
d=$1
sh media/dual/fixtures.sh "$d"
export TMPDIR="$PWD/$d"
audio() {
    ffmpeg -nostdin -v error -filter_complex_threads 1 -filter_threads 1 \
        -f lavfi -i sine=frequency=450:duration=2:sample_rate=48000 \
        -af "volume=0:enable='gte(t,1)'" -vn -threads 1 "$@"
}
audio -c:a libvorbis -cluster_time_limit 500 -live 1 "$d/vorbis.webm"
for codec in libopus flac; do
    audio -c:a "$codec" -strict experimental -frag_duration 500000 \
        -movflags +empty_moov+default_base_moof "$d/$codec.mp4"
done
for f in "$d"/audio.* "$d"/vorbis.webm "$d"/libopus.mp4 "$d"/flac.mp4; do
    echo "$f"
    ffprobe -v error -protocol_whitelist file -show_entries stream=codec_name,profile,codec_tag_string,sample_rate,start_time,time_base,duration -of csv "$f"
done
