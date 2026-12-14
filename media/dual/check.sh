#!/bin/sh
# Local synthetic files only. Wrap this entire gate with tests/monitor.py.
set -eu
ulimit -c 0
d=$(mktemp -d "$PWD/tmp/dual-check.XXXXXX")
export TMPDIR="$d"
echo "Fixture workspace: $d"
rel="tmp/${d##*/}"
sh media/dual/fixtures.sh "$rel"
sh media/dual/build.sh "$rel/lilt-dual"
cp build/lilt-media "$d/lilt-media"
cc -std=c11 -g -O1 -Wall -Wextra -Wpedantic -Werror -DLILT_MEDIA_ISOLATED "$@" \
   media/dual/test.c media/dual/dual.c media/mse/mse.c media/inline_video.c \
   $(pkg-config --cflags --libs gio-2.0) -o "$d/check"
cd "$d"
./check
# Only generated fixtures and their outputs. Restrict ffprobe to the expected
# container and local file protocol. No URLs are ever supplied.
probe() {
    ffprobe -v error -protocol_whitelist file -f "$container" "$@"
}
hash_track() {
    probe -select_streams "$2" -show_packets -show_entries packet=data_hash \
        -show_data_hash sha256 -of default=nw=1:nk=1 "$1" > packets.txt
    grep '^SHA256:' packets.txt > "$3"
}
for fmt in mp4 webm; do
    if [ "$fmt" = mp4 ]; then container=mov; else container=matroska; fi
    hash_track "video.$fmt" v:0 v.orig
    hash_track "audio.$fmt" a:0 a.orig
    for us in 0 250000 -125000; do
        mux="mux$us.$fmt"
        hash_track "$mux" v:0 v.new
        hash_track "$mux" a:0 a.new
        cmp v.orig v.new
        cmp a.orig a.new
        probe -show_entries stream=codec_name,start_time -of csv=p=0 "$mux" > starts.txt
        awk -F, -v fmt="$fmt" -v req="$us" '
          NR==1 {v=$2;vc=$1}
          NR==2 {a=$2;ac=$1}
          END {
            if (NR!=2 || v=="N/A" || a=="N/A") exit 1;
            if (fmt=="mp4" && (vc!="h264" || ac!="aac")) exit 1;
            if (fmt=="webm" && (vc!="vp9" || ac!="opus")) exit 1;
            got=(a-v)*1000000; delta=got-req;
            printf "%s/%s requested %d us, demuxed %.0f us (raw packet timestamps)\n",vc,ac,req,got;
            # Opus has a codec pre-skip in WebM, usually 6.5 ms rounded to 7.
            tol=fmt=="webm"?8000:1000;
            if (delta>tol || delta< -tol) exit 1;
          }' starts.txt
    done
    echo "$fmt all output packet hashes verified: $(wc -l <v.orig) video / $(wc -l <a.orig) audio"
done
