#!/bin/sh
# Synthetic six-second WebM, local lavfi only. No display or devices.
set -eu
case "$1" in tmp/realrate/*) ;; *) exit 2;; esac
file="$1/pattern.webm"
export TMPDIR="$PWD/$1"
ffmpeg -nostdin -v error -filter_threads 1 -filter_complex_threads 1 \
    -f lavfi -i testsrc2=s=1280x720:r=24:d=6 \
    -f lavfi -i sine=frequency=450:duration=6:sample_rate=48000 \
    -vf "drawbox=x=576:y=296:w=128:h=128:t=fill:color=red:enable='lt(t,2)',drawbox=x=576:y=296:w=128:h=128:t=fill:color=lime:enable='between(t,2,4)',drawbox=x=576:y=296:w=128:h=128:t=fill:color=blue:enable='gte(t,4)'" \
    -af "volume=0:enable='between(t,2,4)'" \
    -c:v libvpx-vp9 -b:v 1800k -deadline realtime -cpu-used 8 -lag-in-frames 0 \
    -g 24 -threads:v 2 -row-mt 1 -pix_fmt yuv420p \
    -c:a libopus -b:a 64k -threads:a 1 -cluster_time_limit 500 -live 1 "$file"
ffprobe -v error -protocol_whitelist file -show_entries \
    stream=codec_name,profile,width,height,r_frame_rate,start_time,nb_read_packets \
    -count_packets -of csv "$file"
wc -c "$file"
