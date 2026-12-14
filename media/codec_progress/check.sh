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
# Use the ordinary helpers once Vorbis is supported. The original stock
# vs candidate experiment is preserved in this directory's baseline notes.
cp build/lilt-dual build/lilt-media build/lilt-progress "$d/"
cc -std=c11 -O1 -g -Wextra -Wall -Wpedantic -Werror -DLILT_MEDIA_ISOLATED "$@" \
   media/codec_progress/proof.c media/dual/dual.c media/mse/mse.c media/inline_video.c \
   media/incremental/progress.c $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/proof"
cd "$d"
timeout 20 ./proof candidate
