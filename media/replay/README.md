# Replay and a retained progressive range

A small C adapter for an authorized local synthetic clip. It sits on top of
the [progressive presenter](../incremental/PRESENTATION.md) and
[split-track presenter](../splitprogress/README.md). It does not ingest
web pages, attach network sources, seek a remote server, open a real device,
or implement the complete HTMLMediaElement or Media Source APIs.

## Integrate

Add `media/replay/replay.c` to a host already built for split progressive
playback. Link the same GIO libraries and the existing sibling
`lilt-progress`. No new build flags. The internal
`lilt_presenter_sample` in `media/incremental/track_internal.h` atomically
reports whether the producer has drained the current input, finished, or
hit bounded queue backpressure at a particular tick. The original public
presenter API is unchanged.

Use a single owner thread, only after the caller verifies document,
source identity and user authorization. Use the wrapper *instead of* a
parallel copy of either lower-level presenter.

- Create with `lilt_replay_new(mime, dummy_pcm, &err)` for one multiplexed
  buffer or `lilt_replay_new_split(video_type,audio_type,offset_us,&err)`
  for a pair. Split offsets keep the previous ±5 s convention. All PCM
  is counted in memory, never routed to hardware.
- Append a slice using `lilt_replay_append_bytes(p,audio,owner,offset,n,&err)`.
  Use FALSE for the single stream or separate video and TRUE only for
  separate audio. Pass the **same original bounded GBytes** and new offsets
  for successive slices. The cache takes one reference per distinct backing
  object, not a copy of every cumulative prefix. Drop your own references
  normally after the last append. Avoid distinct subviews backed by hidden
  large allocations, which GLib does not expose; only the visible backing
  size can be accounted. `lilt_replay_append` copies the specified raw bytes.
- This is append-only: offsets select bytes from an object; they do not
  replace an earlier media interval. Append only the new suffix. The cache
  caps combined logical input and the sum of distinct visible backing sizes
  independently at 4 MiB, with at most 4,096 non-coalesced spans. A large
  backing object counts in full even for a one-byte slice. The capacity
  accessor describes logical input, not a guarantee that a new backing
  object fits. Each tick feeds at most 32 slices and 128 KiB per input to
  existing bounded parser/decoder queues. Do not interpret enqueue success
  as completed validation; errors can arrive on later ticks.
- Call `lilt_replay_finish` once for each complete stream. Keep the replay
  object even after ENDED if the user may restart it. On navigation,
  failure, cancellation or close, call `lilt_replay_free`. This releases
  the cache, joins a pending retirement and reaps active helpers.
- Drive `lilt_replay_tick` every 16–33 ms, including during pause and seek,
  using 0 for real monotonic time or a supplied positive microsecond clock.
  The returned `LiltReplayView.media` follows the existing Cairo RGB24
  presentation contract. Pixels are borrowed until the next tick or free.
  The wrapper never touches GTK or starts its own GUI timer.
- Pause freezes presentation; bounded decoding can continue. A deliberate
  seek while paused resolves to the requested time and leaves it paused.
  `lilt_replay_seek` queues a new target, coalescing pending targets;
  `lilt_replay_restart` explicitly rewinds and resumes. Use `view.seeking`
  for an in-progress scrub, and `view.generation` to distinguish a completed
  seek from a simple redraw. Avoid sending a new seek on every timer tick.

## Range and clock semantics

`lilt_replay_range` returns at most **one** retained interval: a continuous,
zero-based, half-open [0, end) in microseconds. Before decoder output, or
after failure, there is no range. End is the highest observed decoded
presentation horizon for this retained source, not the fraction of bytes
received, a guaranteed duration, or a complete seek index. It survives
backwards seeks; reconstructed playback may still be catching up.
Muxed durations inherit cadence estimation from the presenter and the
furthest decoded track. Split mode reports the common playable horizon,
and separately exposes track-local video/audio horizons excluding offsets.
As before, each stream must be timestamp-continuous with one initialization
sequence. No sparse intervals, timestamp discontinuities, source splices,
gap filling, eviction, byte-level append-window edits or variant changes are
implemented. The decoder rejects some invalid timestamps but does not
identify every gap. Do not supply discontinuities; start a new object instead.

Negative targets and targets beyond the 60 s worker ceiling plus the
chosen split delay are rejected immediately. A valid target beyond the
current horizon retains the old image and media time and waits for more
bytes. No timer invents an end. If the complete clip drains before that
target, the request clamps to the actual end and reports ENDED. A target
before the first real picture timestamp can show no picture until that
timestamp. At the target, the latest eligible picture remains visible.
A muxed seek waits for evidence of subsequent requested track data or the
explicit producer boundary, rather than treating the first picture as
proof that interleaved PCM has already caught up.

Backward seek and restart rebuild from the retained prefix, not a keyframe
index. Complexity is linear in the replayed prefix. The old engine retires
on one short-lived background thread before a replacement launches; no
overlapping old and new decoders. One copied front image is retained
during the seek, at most 1280 × 720 × 4 bytes. Catch-up advances at most
four 250 ms logical steps per tick. A blocked source can take arbitrarily
long to supply new bytes. `media.samples` is a per-pass timeline cursor.
`played_samples` is the cumulative dummy-sink count outside seek catch-up;
skipped samples do not produce displayed meter peaks.

## Reproduce

Run from the repository root with fresh monitor labels. The harness builds
only in ignored temporary directories. No X server, user screen, camera,
audio driver, network or extra project binary is needed. Sanitizers
instrument the host, not the confined decoder or prebuilt codec libraries.

```sh
/usr/bin/python3 tests/monitor.py replay-local taskset -c 0-2 sh media/replay/check.sh
/usr/bin/python3 tests/monitor.py replay-local-asan taskset -c 0-2 \
  env ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  sh media/replay/check.sh -fsanitize=address,undefined -fno-omit-frame-pointer
```

Six groups cover invalid requests and truncated input, cancellation before
and after sealing, and MP4/WebM in both muxed and independent modes. The
harness uses a 20 ms logical clock with shorter sleeps for testing, not
a real-time user benchmark. It checks progressive ranges, red while
waiting for an unbuffered seek, blue at 1.25 s before the last append,
paused coalesced rewind to 0.25 s, a held seek until 1.8 s becomes available,
EOS, full replay, beyond-end clamping, and a final seek to 0.5 s. Real
CPU Cairo pixels and 24 kHz dummy samples are checked. A replay advances
48 pictures and 48,640 samples for AAC or 48,000 for Opus.
