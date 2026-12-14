# Private RGB / action channel

Separate from the shipping application, public script observer and old
hash-pinned session. The GTK receiver is started in a disposable namespace
attached to a brand-new Xvfb only. It accepts up to ten 800×600 RGB24
frames per session. Each 48-byte native-endian record includes version,
fresh session key, document, generation and an ascending frame number.
These are correlation labels, **not authentication**. The broker exclusively
owns the pipe endpoints. Only the broker may pair the vetted processes.
An explicit prompt arms one click or page lifecycle transition after a
verified native readback. While suspended only resume is allowed. The
receiver never sees script, compressed media, page URLs, a profile or
the real display. This is not a general remote-display protocol.

### Short decoder integration

From the project root on the controlled WTDLA Linux image with the
isolated media build already selected, first verify host headroom. Use
a different monitor run name for each rerun. Require exit zero and
no pressure flags at each step.

```sh
unset DISPLAY XAUTHORITY WAYLAND_DISPLAY
mkdir -p tmp/clip84
watch_run() { name=$1; shift; /usr/bin/python3 tests/monitor.py "$name" "$@" && grep -Fq '"flags": []' "tmp/$name.json"; }
watch_run clip84-encode ffmpeg -v error -nostdin -y -f lavfi -i testsrc2=s=800x600:rate=24:duration=0.625 -frames:v 15 -an -pix_fmt yuv420p -c:v libx264 -threads 1 -profile:v baseline -crf 22 -movflags +faststart tmp/clip84/fixture.mp4
watch_run clip84-probe ffprobe -v error -select_streams v:0 -show_entries frame=best_effort_timestamp_time -of json tmp/clip84/fixture.mp4
watch_run clip84-build make -s -j1 -f Makefile -f tests/isolated/screen/screen.mk screen-check-build
watch_run clip84-test /usr/bin/python3 -B -O tests/isolated/screen/check.py
```

The verifier consumes `tmp/clip84-probe.out`. Move the new probe log to
that expected name when using a new monitor prefix. The generation pin
assumes the tested local encoder version. Different bytes are refused.
The CLI only creates and timestamps the synthetic source; playback uses
Lilt's own isolated decoder bridge. It decodes all 15 silent H.264 frames,
checks EOF and samples three for GTK, with timing from Lilt's normalized
24 fps output. The original source has matching PTS. Independent X11
window-only captures verify the actual rendered bytes. Do not infer
continuous 24 fps playback, audio support, browser speed or live video
site support from this discrete check.
