# Separate video and audio track assembly

This small C11 adapter accepts **two complete byte buffers** owned by an
authorized local document. It copies packets, not decoded images or samples.
It does not receive page scripts, locations, file names, network access or
device handles. It is not a download tool, manifest parser, live streaming
engine or DRM implementation.

## Host contract

Link `media/dual/dual.c` with GIO. On Linux with the existing verified
[Lilt decoder prerequisites](../decoder/README.md), build the second helper
with `sh media/dual/build.sh build/lilt-dual` beside the browser. The helper's
dependencies are `media/dual/worker.c`, `media/dual/build.sh`,
`media/decoder/isolate.h` and `media/decoder/build.sh`. The build checks
the same pinned distro headers and library versions; there is no automatic
installation. This worker links the same GPL-enabled Ubuntu FFmpeg shared
libraries as the existing restricted decoder, excluding the resampling and
scaling libraries. The package, source and licensing notes there also apply
to this build.

```c
GBytes *muxed = lilt_dual_mux(video, audio, "video/mp4", 0, cancel, &error);
```

- Use off the UI thread, only with independently authorized complete
  tracks for one document. The first track must be video only, the second
  audio only, with exactly one stream per input. Select the exact output
  family `video/mp4` for H.264 and AAC, or `video/webm` for VP8/VP9 and
  Opus/Vorbis. Tested here: fragmented MP4 H.264/AAC and WebM VP9/Opus.
- Combined input **and** output are each limited to 4 MiB. Limit concurrent
  sessions separately. Input ownership is unchanged. Success returns a new
  owned immutable GBytes reference; a NULL result includes a GError if
  requested. Pass successful bytes to the existing MSE framing checks
  and isolated player only after rechecking document and gesture policy.
  The caller discards stale results and cancels on navigation/close.
- Packet timestamps are rescaled to the selected output time base and
  normalized relative to each track's first presentation packet. Positive
  `audio_offset_us` moves the audio start later, negative delays video.
  Accepted range: ±5,000,000 microseconds. The input timeline must have
  monotonically increasing decode order; stream changes, arbitrary edits,
  encrypted media and discontinuities are outside this subset. There is no
  automatic clock discovery, quality switching, drift correction or mixing.
- **Isolated playback:** initial offsets survive into the 24 kHz PCM and
  24 fps RGB streams. The worker uses the earliest effective presentation
  start, accounts for first-packet skip or codec delay, and adds digital
  silence before late audio or black frames before late video. It recomputes
  this origin on seek or unmute. For shifted clips with a known duration,
  it holds the final frame or pads PCM as needed, bounded by five seconds
  plus one presentation slot. A time-base tick and video frame rounding still
  limit precision. This does not add timestamp handling to the CLI fallback
  or expose new script controls.

## Process boundary

The host seals both input buffers in an anonymous descriptor and locates
only its own sibling `lilt-dual`. Before reading stdin the disposable worker
installs the existing Linux filter and resource limits (4 CPU seconds, 8 s
watchdog, 768 MiB address-space ceiling, no-new-privileges, no file opens,
network, new threads, device calls or exec). Inputs and output are bounded
custom AVIO memory contexts. MOV external references and secondary protocol
opens are disabled. Both stream roles, codecs, dimensions, sample rates,
channel counts, packet sizes, timestamps and counts are bounded. No codec is
opened for encoding or decoding by the muxer. Output is emitted only after
the trailer, through a separate parent-capped pipe. There is no CLI fallback.
This is a prototype using the existing local system libraries, not a security
certification for remote media.

## Synthetic checks

Run from the project root after building the isolated `build/lilt-media`.
Use a new monitor label for each run and inspect any alerts before continuing.
No browser, X display, speaker or input device is needed. SDL2 must support
its dummy output driver for the timing test. The script creates
independent two-second tracks, compiles the helper and harness only under a
fresh ignored `tmp/dual-check.*` directory, and uses FFprobe only on its own
synthetic fixtures. The sanitizer mode instruments the client, MSE parser,
playback adapter and harness, not the confined programs or distro libraries.

```sh
/usr/bin/python3 tests/monitor.py dual-local taskset -c 0-3 sh media/dual/check.sh
/usr/bin/python3 tests/monitor.py dual-clock taskset -c 0-3 sh media/dual/timing.sh
/usr/bin/python3 tests/monitor.py dual-sanitized taskset -c 0-3 \
  env ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  sh media/dual/check.sh -fsanitize=address,undefined -fno-omit-frame-pointer
```

The gate compares SHA-256 of every compressed video and audio packet in
each of three outputs per format, checks both stream start times, and feeds
the zero-offset results to the actual isolated playback API. In the initial
Linux run, MP4 retained 48 video and 95 audio packets, WebM 48 and 101.
For requested 0, +250 and −125 ms shifts, measured audio minus video starts
were 0, +250 and −125 ms for AAC, and −7, +243 and −132 ms for Opus. Both
aligned outputs rendered 24 red then 24 blue frames, changing at 1.000 s.
The first fully quiet 1/24-second PCM block began at 1.041666 s. Seeking
to 1.5 s yielded a blue frame and silence. No actual audio playback, live
site access or macOS validation is implied.


The separate timing gate runs ten cases across the two containers: 0,
+250 ms, −125 ms and both ±5 s limits. It checks every frame and submits
each paired PCM block to a paused SDL dummy queue. It checks the queue
length, explicitly discards the block, and separately verifies asynchronous
draining with one silent block. No inference about output-device latency is
made. In the Linux run, the first sample above the test threshold (500 in
signed 16-bit PCM, sample indices from zero) moved from 514 to 6514 for AAC
and 1 to 6001 for Opus when delayed 250 ms. Both video streams shifted from
first red slot 0 and first blue slot 24 to slots 3 and 27 for −125 ms.
At the limits the equivalent shifts were 120,000 audio samples or 120
video slots. Each case also checks five seeks against sequential RGB and
PCM, an audio sidecar reset, and terminal cancellation.
