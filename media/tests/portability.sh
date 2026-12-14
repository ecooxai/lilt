#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
mkdir -p build
work=$(mktemp -d "$PWD/build/media-portability.XXXXXX")
echo "Isolated fixture: $work"
mkdir -p "$work/media/tests" "$work/bin" "$work/tmp"
export TMPDIR="$work/tmp"
# No display, device, desktop or user files. Resolve two empty fixture files.
: > "$work/bin/ffmpeg"
: > "$work/bin/ffprobe"
chmod 700 "$work/bin/ffprobe"
cc -std=c11 -Wall -Wextra -Wpedantic -Werror "$@" media/tests/test_runtime.c \
    $(pkg-config --cflags --libs gio-2.0) -o "$work/runtime"
"$work/runtime" "$work/bin"

# Exercise production code with the portable pipe()/fcntl() and unlinked-file
# branches forced. Keep Linux child resource limits; do not fake __APPLE__.
cp media/inline_video.c media/inline_video.h media/runtime.h "$work/media/"
cp media/tests/test_inline_video.c media/tests/inline-video.sh "$work/media/tests/"
(
    cd "$work"
    sh media/tests/inline-video.sh -DLILT_TEST_PORTABLE_FD "$@"
)
# A temporary name must never survive EOF, cancel, or a failed probe.
for path in "$work"/tmp/lilt-*; do
    test ! -e "$path" || { echo "Unexpected leftover temporary clip" >&2; exit 1; }
done
echo 'ok: no temporary clip files remain'
