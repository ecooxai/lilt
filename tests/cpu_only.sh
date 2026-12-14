#!/bin/sh
# Compare the ordinary app, explicit CPU and unavailable acceleration on a
# private, disconnected display. No host X server, user profile or GPU device.
set -eu
cd "$(dirname "$0")/.."
root=$PWD
test -x build/lilt && test -x build/gui-test
case "${1:-}" in
    "") set -- ;;
    --dual-vm)
        test "$#" -eq 1
        set -- --ro-bind "$root/build/lilt-js" /app/build/lilt-js \
               --ro-bind "$root/build/lilt-js-v8" /app/build/lilt-js-v8 \
               --setenv LILT_CPU_TEST_VM both
        ;;
    *) echo "Usage: sh tests/cpu_only.sh [--dual-vm]" >&2; exit 2;;
esac
exec /usr/bin/bwrap --unshare-all --clearenv --new-session --die-with-parent \
    --cap-drop ALL --ro-bind /usr /usr --ro-bind /lib /lib --ro-bind /lib64 /lib64 \
    --ro-bind /bin /bin --ro-bind /etc/fonts /etc/fonts \
    --ro-bind /etc/ld.so.cache /etc/ld.so.cache \
    --symlink /usr/share/X11/xkb /etc/X11/xkb --dir /var/lib/xkb \
    --proc /proc --dev /dev --tmpfs /tmp --dir /tmp/home \
    "$@" --ro-bind "$root/build/lilt" /app/build/lilt \
    --ro-bind "$root/build/gui-test" /app/build/gui-test \
    --ro-bind "$root/examples" /app/examples \
    --ro-bind "$root/tests/cpu_only.py" /app/tests/cpu_only.py \
    --chdir /app --setenv HOME /tmp/home --setenv PATH /usr/bin:/bin \
    --setenv LANG C.UTF-8 --setenv NO_AT_BRIDGE 1 --setenv GDK_BACKEND x11 \
    --setenv VK_DRIVER_FILES /tmp/no-icd --setenv VK_ICD_FILENAMES /tmp/no-icd \
    --setenv GDK_GL disable --setenv SDL_AUDIODRIVER dummy \
    --setenv GSETTINGS_BACKEND memory --setenv GIO_USE_VFS local \
    /usr/bin/xvfb-run -n 119 -s '-screen 0 1280x900x24 -extension GLX -extension DRI3 -nolisten tcp' \
    /usr/bin/python3 -B /app/tests/cpu_only.py
