#!/bin/sh
# Run under tests/monitor.py. All outputs are private, under ignored tmp/.
set -eu
ulimit -c 0
PATH=/usr/bin:/bin
export PATH
unset CDPATH C_INCLUDE_PATH CPATH LIBRARY_PATH COMPILER_PATH GCC_EXEC_PREFIX
sh media/decoder/build.sh --available
d=$(mktemp -d tmp/dual-codec-XXXXXX)
export TMPDIR="$PWD/$d"
echo "Workspace $d"
sh media/codec_probe/fixtures.sh "$d"
cp build/lilt-dual build/lilt-media "$d/"
mkdir "$d/stock" "$d/candidate"
cp build/lilt-progress "$d/stock/"
# Change only the WebM audio codec set in one private test build. Leave
# the production source, worker sandbox, host and application untouched.
expr='if (mp4 ? id!=AV_CODEC_ID_AAC : id!=AV_CODEC_ID_OPUS) return -1;'
test "$(grep -Fc "$expr" media/incremental/worker.c)" = 1
sed 's/: id!=AV_CODEC_ID_OPUS) return -1;/: id!=AV_CODEC_ID_OPUS \&\& id!=AV_CODEC_ID_VORBIS) return -1;/' \
    media/incremental/worker.c > "$d/candidate/worker.c"
grep -F 'id!=AV_CODEC_ID_OPUS && id!=AV_CODEC_ID_VORBIS' "$d/candidate/worker.c"
cc -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror -fstack-protector-strong \
   -fPIE -pie -Wl,-z,now,-z,relro,-z,noexecstack -Imedia/incremental \
   -isystem "$PWD/tmp/lilt-av-headers/x86_64-linux-gnu" \
   "$d/candidate/worker.c" -l:libavformat.so.58 -l:libavcodec.so.58 -l:libavutil.so.56 \
   -l:libswscale.so.5 -l:libswresample.so.3 -o "$d/candidate/lilt-progress"
cc -std=c11 -O1 -g -Wextra -Wall -Wpedantic -Werror -DLILT_MEDIA_ISOLATED "$@" \
   media/codec_progress/proof.c media/dual/dual.c media/mse/mse.c media/inline_video.c \
   media/incremental/progress.c $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/proof"
cd "$d"
for mode in stock candidate; do
    cp "$mode/lilt-progress" ./lilt-progress
    timeout 20 ./proof "$mode"
done
