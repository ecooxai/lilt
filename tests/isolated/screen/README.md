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

### Private HTTPS role split

The new dry-run script role is built separately from the network-free
public observers; neither those targets nor the production browser gain
a display mode or network option. There are three linked roles:

* A C broker owns a private TLS database, no cookie jar or proxy, exactly
  two loopback authorities, and a fixed method/path/query plan. It checks
  the HTML byte segments around the chosen numeric peer, the CSP and the
  complete controller bytes before handing them off. Each slot has one
  hop, exact MIME and 650 ms maximum under the same outer byte and time
  budget. Scope: 12 KiB markup, 4 KiB script and one 64-byte data slot.
* An independently verified worker in private namespaces receives the
  checked reply. It independently validates the markup pins, controller
  integrity digest (SRI), policy, and origin. It runs Lilt's own DOM,
  CSS, hit tester, QuickJS and software renderer under the same pre-input
  syscall filter, two pipes, 256 MiB AS, 2 s CPU / 3 s wall. Only this
  synthetic VM adapter includes the existing fixture Fetch queue. Its
  internal transfers are in-memory calls, not sockets or open-ended
  writes. No script strings, URLs or data from the page select the
  broker's destination. Network operations are never linked into this
  worker. No general page or CLI entry point.
* The GTK receiver above accepts a complete RGB frame, checks its own
  native readback and returns one event for each prompt. The test
  controller pairs events and issued slots, independently captures selected
  window-only PNGs, verifies pixels, and reaps all temporary processes.

A and B are two HTTPS ports on the same loopback host with one temporary
test CA, not independent DNS names. The positive sessions reverse their
roles. Two different approved JSON replies select different palettes in
the same script. The controller checks credentials are absent, Origin is
exact, and blocked, redirected, pending, untrusted or stale replies cannot
generate a visible success. The tests remain intentionally finite,
synchronous per event, and synthetic. No user session, public pages,
audio/video, production GPU or production profile are accessed here.
The small sailboat and its progress decoration are static CSS artwork.

```sh
watch_run screen-build make -s -j1 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/paint.mk -f tests/isolated/screen/screen.mk screen-https
watch_run screen-check /usr/bin/python3 -B -O tests/isolated/screen/https.py
```


### Ordered segment delivery, cancellation and sealed playback

A second pinned document gets a compact fragmented AVC clip through
six sequential Fetch GETs to the peer. The broker validates the declared
resource index, TLS, exact origin and ACAO, MIME, strong ETag, individual
SHA-256 and aggregate SHA-256. No labels, URLs or headers from the page
are used to derive a new request. The worker independently verifies each
chunk before constructing a Response. The six array buffers enter the
ordinary MediaSource path. No decoder starts before a real X pointer
event is acknowledged and hit-tested on that document's native video.
The test compares the bytes returned by the sealed SourceBuffer against
the actual original, then sends **only the returned bytes** to Lilt's
isolated media adapter.

The silent, one-second, 480×270 movie has 24 decoded frames. Four are
displayed at 0, 250, 500 and 750 ms followed by the last image and an
ended event at one second. The test checks every presented row, a CSS
playback indicator driven by actual DOM metadata/time events, the entire
GTK readback, all media timestamps and process exits. This verifies the
integration, not continuous 24 fps, audio or adaptive playback. A hung
third response is explicitly cancelled by closing the request channel.
Require the broker to terminate **before** releasing that response, not
merely to discard late bytes. Also cancel while the first frame awaits
acknowledgment. Fresh sessions after both cancellations must play to the
end in opposite origin directions. These are fresh renderer generations
and windows, not continuity in a shipping browser tab.

```sh
mkdir -p tmp/movie86
watch_run movie86-encode ffmpeg -v error -nostdin -y -f lavfi -i testsrc2=s=480x270:rate=24:duration=1 -frames:v 24 -an -pix_fmt yuv420p -c:v libx264 -threads 1 -g 6 -keyint_min 6 -sc_threshold 0 -profile:v baseline -level 3.0 -crf 23 -movflags +empty_moov+default_base_moof+frag_keyframe tmp/movie86/fragmented.mp4
watch_run movie86-probe ffprobe -v error -select_streams v:0 -show_entries frame=best_effort_timestamp_time -of json tmp/movie86/fragmented.mp4
watch_run movie86-build make -s -j1 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/paint.mk -f tests/isolated/screen/screen.mk screen-movie
watch_run movie86-tls /usr/bin/python3 -B -O tests/isolated/screen/https.py
watch_run movie86-play /usr/bin/python3 -B -O tests/isolated/screen/playback.py
```

As above, use the exact test image and prior generated probe name.
The input hash is deliberately fixed: a different encoding build needs
an independent review, never auto-refresh the pins from a failed run.
Use clean output folders and preserve prior reports before re-running.

### Stream before the final GETs; interrupt and reload

A second fixed encoding of testsrc2 has an AAC sine track, decoded to
an anonymous muted counter only; no audio device is opened. Unlike the
sealed example, the first four chunks are all that exist at the wall
between playback start and the first frame. Neither of the two remaining
GETs is authorized before a real video click and the readback of that
frame. After an advancing timeupdate, the script asks the broker for the
tail. The broker authenticates origin, ETag and every subsequent chunk.
The independent MediaSource seal must match the exact original prefix.
The player feeds only the additional bytes to the same decoder. The
process never sees the full clip before a real presentation, and it may
not reopen or switch files.

The test also holds GET five open until a native F5 interrupts TLS,
the guest and the decoder. The same mapped GTK process must blank its
old surface, accept a new document and generation, then play a fresh
load. Escape stops the current playback and requires teardown instead.
The two host commands never enter page JavaScript, nor can they select
a URL or authorize a media request. Input is still synthetic, initiated
by a test harness sending X events on a new private virtual display.
The bridge supports only the pinned local profiles; no public authority.

```sh
mkdir -p tmp/live87
watch_run live87-encode ffmpeg -v error -nostdin -y -f lavfi -i testsrc2=s=480x270:rate=24:duration=1 -f lavfi -i sine=frequency=392:sample_rate=48000:duration=1 -map 0:v:0 -map 1:a:0 -c:a aac -ac 1 -b:a 48k -pix_fmt yuv420p -c:v libx264 -threads 1 -g 6 -keyint_min 6 -sc_threshold 0 -profile:v baseline -level 3.0 -crf 24 -movflags +delay_moov+default_base_moof+frag_keyframe tmp/live87/clock.mp4
watch_run live87-probe ffprobe -v error -show_entries frame=media_type,best_effort_timestamp_time,nb_samples -of json tmp/live87/clock.mp4
watch_run live87-build make -s -j1 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/paint.mk -f tests/isolated/screen/screen.mk screen-stream
watch_run live87-ordered /usr/bin/python3 -B -O tests/isolated/screen/playback.py
watch_run live87-present /usr/bin/python3 -B -O tests/isolated/screen/stream.py
```

The instrumentation samples four frames per second, validates every
decoded timestamp and inspects muted PCM counts. This does not measure
uninterrupted browser playback, audio output, A/V sync or streaming
through an arbitrary website.
