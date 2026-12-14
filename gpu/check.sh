#!/bin/sh
# Invoke under tests/monitor.py. All selectors are confined to this process tree.
set -eu
umask 077
unset DISPLAY WAYLAND_DISPLAY
mkdir -p tmp/gpu
rt=$(mktemp -d tmp/gpu/runtime.XXXXXX)
trap 'rm -rf "$rt"' EXIT
export XDG_RUNTIME_DIR="$PWD/$rt" XDG_CACHE_HOME="$PWD/$rt"
export __GL_SHADER_DISK_CACHE=0 MESA_SHADER_CACHE_DISABLE=true LP_NUM_THREADS=2
export TMPDIR="$PWD/$rt"
ulimit -c 0
bin=build/gpu/lilt-gpu
[ -x "$bin" ] || { echo "Run sh gpu/build.sh first" >&2; exit 77; }
check() {
    result=$1
    shift
    code=0
    timeout -k 1 12 "$bin" "$@" > "$rt/result" || code=$?
    cat "$rt/result"
    if [ "$result" = maybe ] && [ "$code" = 77 ]; then result=77; fi
    [ "$result" = maybe ] && result=0
    [ "$code" -eq "$result" ] || { echo "Unexpected $code for $*" >&2; exit 1; }
    case $result in
        0) grep -F '"available":true' "$rt/result" >/dev/null
           grep -F '"status":"ok"' "$rt/result" >/dev/null;;
        77) grep -F '"available":false,"status":"unavailable"' "$rt/result" >/dev/null;;
    esac
}
# The default Vulkan driver set may be hardware, software, or absent.
test_mode=--self-test
if [ "${1:-}" = --series ]; then test_mode=--series; fi
check maybe --hardware "$test_mode"
check maybe --software --self-test

# Explicitly empty driver set. Exercise both requests without a native adapter.
export VK_ICD_FILENAMES="$PWD/$rt/absent.json" VK_DRIVER_FILES="$PWD/$rt/absent.json"
check 77 --hardware --self-test
check 77 --software --self-test

# Optional local CI fixture: software must never be classified as hardware.
lvp="$PWD/build/gpu/lavapipe/lvp.json"
if [ -r "$lvp" ]; then
    export VK_ICD_FILENAMES="$lvp" VK_DRIVER_FILES="$lvp"
    check 77 --hardware --self-test
    check 0 --software "$test_mode"
else
    echo "SKIP: private Lavapipe fixture not extracted"
fi
