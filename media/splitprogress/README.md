# Synchronized incremental video and audio tracks

This independent C stage takes two **already-authorized local byte streams**,
not URLs, manifests or file names. It does not require a completed source,
remux the tracks, reopen growing snapshots, invoke an existing web engine,
or touch a device. There is no public-site integration here.

## Integration

Include `media/splitprogress/split.h`. Link `split.c` with the existing
`media/incremental/{presenter,progress}.c` and `media/mse/mse.c` using GIO.
Rebuild the matching sibling `lilt-progress` with the existing
`sh media/incremental/build.sh build/lilt-progress` rule. The new
`media/incremental/track_internal.h` declares the private constructors and
is a dependency of both incremental host C files and split.c. The isolated
helper reuses the [existing pinned FFmpeg build and policies](../decoder/README.md).
It also accepts role-specific internal modes: exactly one elementary video
track or one elementary audio track in the requested container. The supplied
MIME label alone cannot satisfy the track check. Existing muxed entry points
and modes are unchanged.

Use one owner thread after validating document identity and a playback
gesture. Never enable this test path for unknown remote media.

1. Create a session with `lilt_split_new("video/mp4", "audio/mp4", 0, &err)`
   for fragmented H.264/AAC, or use `video/webm` and `audio/webm` for VP8/VP9
   and Opus or Vorbis. Only same-family pairs are supported. Positive offset delays
   audio; negative delays video, with a ±5 second bound. Delayed video has
   no pixels until its own clock begins. The caller can render a placeholder.
2. An `audio` parameter of FALSE addresses the video stream; TRUE addresses
   the audio stream. Append no more than `lilt_split_capacity(p,audio)`
   bytes with `lilt_split_append`. On WOULD_BLOCK, retry or split the piece.
   Feed the tracks independently: filling one complete input while refusing
   to supply the other can deadlock any bounded scheduler. Limit total
   producer-side memory separately. Track-specific demand flags can already
   be set while buffered content is playing.
3. Drive `lilt_split_tick(p, 0, &out)` every 16–33 ms, or supply a positive,
   monotonically increasing time in microseconds. The single-stream
   [presentation contract](../incremental/PRESENTATION.md) applies to
   `out.media`. Borrow its RGB24 pixel pointer only until the next tick or
   free. PCM is consumed by a **memory-only** sample and peak counter. No
   speaker is opened or offered. `video_us` and `audio_us` are track-local
   positions; their corresponding `*_until_us` values are decoded horizons.
4. Use `lilt_split_pause` for both tracks. Send `lilt_split_finish` to
   each input separately once complete. This only queues the seal request.
   Continue ticking until both tracks reach ENDED. On FAILED, session
   cancellation or navigation, call `lilt_split_free` to cancel and join
   both pollers and reclaim their helpers. No callbacks reach the UI.

## Clock and bounds

Two private poller threads independently drive two sandboxed, single-track
decoder processes. Their child limits and buffers are documented in the
[incremental decoder](../incremental/README.md) and presentation notes.
The pair has a **combined 4 MiB** encoded input cap, two 128 KiB owner
rings, two bounded helper input rings, at most 48 pictures/12 MiB of
queued video and 48,000 unconsumed mono samples. Worker process resource
ceilings apply separately, not as a single pool.

Playback waits for both tracks to produce data. On each tick, both
presenters first observe the same *unchanged* logical time, adjusted for
the chosen offset. The shared clock can advance by at most 250 ms and
never past the smaller adjusted decoded horizon. A missing track freezes
both clocks. Pause and starvation do not accumulate catch-up time. Only a
verified ENDED track stops constraining its peer; its last image or sample
count is held. This allows short codec tails without falsely treating
temporary starvation as EOS. Timestamp continuity within the audio track
uses the first decoded PTS and the resampled 24 kHz clock. There is no
timestamp discontinuity handling, drift estimator, seeking, quality switch,
manifest parser, DRM, or audible real-time playback.

## Verification

From the project root, choose fresh monitor labels. Tests generate separate
synthetic tracks, compile only under ignored `tmp/`, and use offscreen
Cairo image surfaces. No monitor, browser, microphone, speaker, network
connection or downloaded asset is needed. Sanitizers instrument the host
and test, not the isolated helpers or codec libraries.

```sh
/usr/bin/python3 tests/monitor.py split-local taskset -c 0-2 sh media/splitprogress/check.sh
/usr/bin/python3 tests/monitor.py split-local-asan taskset -c 0-2 \
  env ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  sh media/splitprogress/check.sh -fsanitize=address,undefined -fno-omit-frame-pointer
```

Four groups cover role validation, six A/V timelines (MP4 and WebM,
each at 0, +250 and −125 ms), and paired cancellation. The test supplies
a synthetic 16 ms media tick; the shorter sleep between polls accelerates
verification and is not a wall-clock playback benchmark. It withholds all
but 17 audio bytes, plays a tone and red frames, freezes first for missing
audio and then for missing video, pauses, resumes, and paints blue and
consumes quiet samples **before either final chunk is supplied**. Independent
VP9 clusters span 13 frames here versus 12 per fragmented MP4 group. Each
clip ends with 48 video pictures and 48,640 AAC-derived or 48,000 Opus-derived
samples. In the first Linux gate, the measured consumed sample count matched
the track clock exactly on every tick. The blue transition moved from
1.000 to 1.125 seconds for the negative offset. Absolute image and sample
positions include source cadence, codec priming and tick granularity.
