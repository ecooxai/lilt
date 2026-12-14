#!/bin/sh
# No network or camera. Run after "make scripts" from the project root.
set -eu
out=$(mktemp -d "$PWD/tmp/script-tests.XXXXXX")
./build/lilt --dump --screenshot "$out/off.png" examples/script.html | grep 'title="Scripts off".*scripts=0'
./build/lilt --dump --enable-local-scripts --screenshot "$out/on.png" examples/script.html | grep 'title="Script check 50".*scripts=1'
if cmp -s "$out/on.png" "$out/off.png"; then echo 'Expected a changed rendering' >&2; exit 1; fi
printf '<title>Before</title><script>while (true) {}</script>' >"$out/timed.html"
./build/lilt --dump --enable-local-scripts "$out/timed.html" | grep 'title="Before".*scripts=-1'
printf '<title>Before</title><script>document.title = typeof process + "/" + typeof require + "/" + typeof fetch + "/" + typeof std</script>' >"$out/realm.html"
./build/lilt --dump --enable-local-scripts "$out/realm.html" | grep 'title="undefined/undefined/undefined/undefined".*scripts=1'
printf '<title>Before</title><script>document.title="A";</script><script>document.title+="B";</script>' >"$out/two.html"
./build/lilt --dump --enable-local-scripts "$out/two.html" | grep 'title="AB".*scripts=2'
printf '<script>throw new Error("local test")</script>' >"$out/error.html"
./build/lilt --dump --enable-local-scripts "$out/error.html" | grep 'scripts=-1'
printf '6 local script checks complete\n'

