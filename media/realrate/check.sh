#!/bin/sh
# Run through tests/monitor.py. Builds/fixtures live only below tmp/realrate.
set -eu
ulimit -c 0
PATH=/usr/bin:/bin
export PATH
unset CDPATH C_INCLUDE_PATH CPATH LIBRARY_PATH COMPILER_PATH GCC_EXEC_PREFIX
sh media/decoder/build.sh --available
mkdir -p tmp/realrate
d=$(mktemp -d tmp/realrate/run.XXXXXX)
export TMPDIR="$PWD/$d"
echo "Private workspace: $d"
sh media/realrate/fixtures.sh "$d"
m="$PWD/media"
test -x build/lilt-progress || { echo "Build lilt-progress first." >&2; exit 1; }
cp build/lilt-progress "$d/lilt-progress"
cc -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror "$@" \
   "$m/realrate/test.c" "$m/replay/replay.c" "$m/splitprogress/split.c" \
   "$m/incremental/progress.c" "$m/incremental/presenter.c" \
   "$m/mse/mse.c" "$m/timeline/timeline.c" \
   $(pkg-config --cflags --libs gio-2.0 cairo) -o "$d/verify"
(cd "$d" && timeout 30 ./verify)
