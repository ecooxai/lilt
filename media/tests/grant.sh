#!/bin/sh
# Run on a private display. Synthetic fixture only, no input or audio devices.
set -eu
cd "$(dirname "$0")/../.."
ulimit -c 0
mkdir -p tmp
work=$(mktemp -d "$PWD/tmp/virtual-grants.XXXXXX")
export TMPDIR="$work" NO_AT_BRIDGE=1 GSETTINGS_BACKEND=memory
cc -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O1 "$@" \
    media/tests/test_grant.c media/grant.c media/source.c media/clip.c \
    $(pkg-config --cflags --libs gtk+-3.0) -o "$work/test"
"$work/test"
