# Local progressive A/V decoder

This is an **independent Linux decoding stage**, not a new default player,
network loader, script API or streaming-site demo. It accepts only byte
appends and the caller's explicit audio choice, not URLs or disk paths.
The caller must separately authorize its local source, document generation
and playback gesture. Do not enable web-supplied media with this prototype.

## Integration

Link `progress.c` and `../mse/mse.c` with GIO. Build a separate trusted
sibling using `sh media/incremental/build.sh build/lilt-progress` once the
output directory exists. Use the same pinned, distro-verified FFmpeg build,
package notices and license constraints as the [local decoder](../decoder/README.md).
The build has an offline `--available` check. The client does not fall back
to external commands or a different media engine.

One worker-thread owner per session (not the GTK thread):

1. Call `lilt_progress_new("video/mp4", FALSE, &err)` or use `"video/webm"`.
   Use TRUE for PCM only after explicit user opt-in. FALSE does not open
   an audio decoder. Neither mode opens any audio device.
2. Append at most `lilt_progress_capacity(p)` bytes with
   `lilt_progress_append`. On WOULD_BLOCK, split the append or consume
   existing events. A quota overflow is not a request to retry indefinitely.
   This API backs up the source with the existing bounded structural MSE
   parser. As in streaming generally, prefixes can be decoded before the
   final container structure is known. A later terminal error requires
   discarding the session and any queued presentation.
3. Drive `lilt_progress_next(p, &event, timeout_ms, &err)` between appends.
   A FRAME has tightly packed Cairo RGB24 pixels. PCM is mono signed
   16-bit little endian, 24 kHz. Copy either payload before polling again.
   These are **decode-order** events with per-track microsecond presentation
   timestamps, not a wall-clock scheduler. Present and queue on a common
   clock with bounded storage. A fragment can emit many video packets before
   the first audio packet. The caller must not block the input producer
   indefinitely waiting for a particular track.
4. NEED_BYTES is an explicit child read demand at the current byte watermark.
   It persists until more input arrives. TIMEOUT means only that the poll
   budget elapsed (0–2000 ms). PAUSED means event delivery and input
   forwarding are suspended by `lilt_progress_pause(p, TRUE)`; the caller
   must also pause its own presentation clock and any separately queued
   device audio. The decoder may finish processing *already supplied* bytes
   until its bounded output channel applies backpressure.
5. Call `lilt_progress_finish` once the source is complete. Partial input
   can be completed and retried. Continue polling through END to drain
   delayed frames and PCM. ERROR is terminal for decode failures.
   Close on navigation, cancellation or shutdown using
   `lilt_progress_free`, which stops and reaps the worker even while
   it is waiting for input or blocked on output.

## Boundaries

- One nonseekable AVIO context and one continuous demux/decode lifetime per
  session. The helper requests more data immediately before a blocking stdin
  read. A byte watermark distinguishes an already satisfied request from
  real starvation. No repeated decoding of growing snapshots.
- The anonymous local input pair and output pipe have no named endpoint.
  A single batch of at most 16 KiB is outstanding. The host has a 128 KiB
  pending ring and a grow-on-demand validated record (at most
  1280 × 720 × 4 bytes). The 12 MiB presentation queue holds only three
  full 720p pictures; decoded frame count is not a GPU/display rate. Up to
  4 MiB is held in the MSE validator until finish. The close-on-exec channels
  permit no web or device input. The helper uses the same Linux confinement
  as the local decoder before reading its first byte. This includes a
  768 MiB virtual address ceiling, 90 CPU seconds and a 900 s watchdog.
  There is no decoder access to paths, network services or capture devices.
- At most two tracks: H.264/AAC fragmented MP4 or VP8/VP9 with Opus or Vorbis in WebM;
  60 seconds, 3,600 video frames, 1,440,000 PCM samples, fewer than 16,384
  packets, no packet over 1 MiB. Each append is at most 128 KiB; the
  structural validator allows up to 65,536 appends. Audio uses a continuous
  sample clock anchored to the first decoded timestamp. Other codecs
  accepted by the generic MSE type parser need not decode in this worker.
- No seeking, variant switching, dual SourceBuffers, midstream reconfiguration,
  drift correction, encrypted playback, hardware acceleration or public
  script integration. The existing sealed player remains separate. This
  test does not demonstrate real-time A/V playback in the browser.

## Local regression

Run from the project root. Give each invocation a fresh monitor label.
The scripts generate only synthetic clips under ignored `tmp/`. The test
paints to offscreen Cairo surfaces, verifies rendered pixels and submits
PCM blocks to a paused SDL dummy queue, measures its size, then clears it;
this is not physical output or a speaker latency test. The sanitizer run
instruments the client, validator and harness, not the confined helper.

```sh
/usr/bin/python3 tests/monitor.py inc-local taskset -c 0-2 sh media/incremental/check.sh
/usr/bin/python3 tests/monitor.py inc-sanitize taskset -c 0-2 \
  env ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  sh media/incremental/check.sh -fsanitize=address,undefined -fno-omit-frame-pointer
```

The six groups check policy and quotas, both muxed formats, early close
while starved and paused in both formats, and ring backpressure with a
310,272-byte generated video. The A/V tests append an initial 17-byte
prefix, reject premature finish, stop at three actual segment boundaries
for decoder demand and resume, and observe red plus tone, then blue before
providing the last bytes. They compare the full timestamps/payload digest
to a one-append decode of the same clip. The two-second examples produced
24 red and 24 blue frames each, 48,640 AAC-derived samples and 48,000
Opus-derived samples in the first Linux run. The muted larger case delivered
all 48 pictures after backpressure and no PCM.

### Encoder lead-in regression

The incremental AAC path recognizes one complete decoded priming block
at the very start of a track **only if its exact rational end is zero**.
Drop that block before initializing the resampler. Do not move later
track offsets or relax negative-PTS checks; this is not a general edit
list implementation. The existing sub-millisecond timestamp tolerance is
unchanged. A private, locally generated H.264 + AAC fMP4 with 1,024
lead-in samples at 48 kHz verifies the resulting colors, every presentation
timestamp and all 24,064 mono samples at 24 kHz against a separate FFmpeg
reference pass trimmed at time zero. The 64-sample tail is encoded padding,
not proof of a gapless end. The no-audio run also verifies zero PCM and the
same 24 frames. These checks run under `check.sh` without output devices.
