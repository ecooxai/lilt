#!/bin/sh
# Measure one expressly selected command, never the surrounding desktop.
set -eu
name=$1; shift
mkdir -p tmp
start=$(date +%s)
"$@" >"tmp/$name.out" 2>&1 &
pid=$!
printf 'elapsed_s pid cpu_percent rss_KiB pss_KiB\n' >"tmp/$name.samples"
while kill -0 "$pid" 2>/dev/null; do
    fields=$(ps -p "$pid" -o pid=,pcpu=,rss= || :)
    pss=$(awk '/^Pss:/{print $2;exit}' "/proc/$pid/smaps_rollup" 2>/dev/null || :)
    [ -z "$fields" ] || printf '%s %s %s\n' "$(( $(date +%s) - start ))" "$fields" "$pss" >>"tmp/$name.samples"
    sleep 1
done
rc=0; wait "$pid" || rc=$?
tail -12 "tmp/$name.out"
tail -6 "tmp/$name.samples"
exit "$rc"

