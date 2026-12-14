#!/bin/sh
# Optional standalone demonstration: one entirely private software X display.
# XTest supplies ordinary clicks. Does not send or receive any browser wire.
set -eu
umask 077
PATH=/usr/bin:/bin
export PATH
mode=${1:-stream}
case "$mode" in lesson|gold|movie|stream|deny|reload|escape) ;; *) exit 2;; esac
test "$#" -le 1
bin=$(cd "$(dirname "$0")" && pwd -P)/lilt-lab
exec env -i PATH="$PATH" LANG=C.UTF-8 timeout -k 1 17 xvfb-run -a -n 270 \
 -s '-screen 0 1000x800x24 -nolisten tcp -extension MIT-SHM' /bin/sh -ec '
    umask 077
    lab=$1
    action=$2
    case "$action" in reload|escape) profile=held;; *) profile=$action;; esac
    work=$(mktemp -d)
    mkfifo "$work/status"
    "$lab" "$profile" </dev/null >"$work/status" &
    pid=$!
    trap "rm -f -- \"$work/status\"; rmdir -- \"$work\"" EXIT
    complete=0
    while IFS=" " read -r item n a rest;do
        printf "%s %s %s %s\n" "$item" "$n" "$a" "$rest"
        case "$item" in
            MAPPED) window=$a
                test "$(xdotool getwindowname "$window")" = "Lilt | Private surface"
                xdotool windowfocus --sync "$window";;
            ARMED)
                test "$a" = "$window"
                case "$profile" in
                    lesson|gold) x=559; y=509;;
                    *) x=400; y=276;;
                esac
                xdotool mousemove --window "$window" "$x" "$y" mousedown 1 mouseup 1;;
            HELD)
                test "$a" = "$window"
                if test "$action" = reload;then key=F5;else key=Escape;fi
                xdotool key --delay 2 "$key";;
            REAPED) complete=1;;
        esac
    done <"$work/status"
    wait "$pid"
    test "$complete" = 1
 ' lilt-demo "$bin" "$mode"
