# Owner-thread presentation of local progressive media

`presenter.h` adds a presentation clock above [the incremental decoder](README.md).
Link `presenter.c`, `progress.c` and `../mse/mse.c` with GIO and use the
existing Linux `lilt-progress` helper beside the executable. There are no
additional runtime libraries, audio APIs or callbacks into display code.
The caller must verify a local synthetic source, document identity and
playback gesture before creating the session. This is not a network player.

## Contract

Use one owner thread for all calls. The only extra thread is the presenter's
private poller; it launches, drives and reaps the existing isolated helper.
No caller-side function except destruction waits for decoder I/O.

1. Create with `lilt_presenter_new(mime, FALSE, &err)`; TRUE opts into a
   **memory-only** PCM sink. This is not audible output. A failed asynchronous
   launch appears on a later tick, not necessarily at construction.
2. Copy authorized pieces with `lilt_presenter_append`. Send at most
   `lilt_presenter_capacity(p)` bytes each time. A WOULD_BLOCK error means
   retry the same piece after the queue drains, splitting as needed.
   Producer backpressure is expected while paused. Keep the caller's
   own source backlog bounded too. Total session input is limited to 4 MiB.
3. Call `lilt_presenter_tick(p, 0, &out)` every 16–33 ms, or supply one
   positive monotonic microsecond time base throughout. The first tick
   with a playable horizon starts the clock. A single tick catches up by
   at most 250 ms. Input starvation and pause time do not accumulate debt.
4. For non-NULL pixels, wrap `out.pixels` with a read-only Cairo RGB24
   surface using `out.width`, `out.height`, `out.stride`. Paint or copy
   before the next tick, then destroy the temporary surface. The bytes
   are borrowed and valid only until the next tick or free. Do not modify
   them or retain a stale pointer in an asynchronous redraw.
5. Pause and resume via `lilt_presenter_pause(p, TRUE/FALSE)`. Use
   `lilt_presenter_finish` once, after all source bytes are queued. It
   acknowledges a command; parse and completion errors are asynchronous.
   Continue ticking to ENDED or FAILED. On cancellation, navigation or
   teardown call `lilt_presenter_free`. This signals the poller even when
   paused, input-starved or backpressured, joins it, and releases queues.
   An active poll has a 12 ms budget. Thread startup, scheduling, process
   termination and OS reaping are not hard real-time guarantees.

## State and clocks

- READY: waiting for startup, decoder progress, or final cleanup.
- PLAYING: the presentation clock has buffered time. `out.need_bytes`
  can already be true if the helper is waiting for input; feed more bytes
  promptly without waiting for STARVED.
- STARVED: explicit input demand and no buffered presentation time left.
  The last image, sample count and media time hold until more data arrives.
- PAUSED: the owner clock, front image and dummy sink hold. An in-flight
  decoder operation may finish privately.
- ENDED: the decoder has finished and presentation queues have drained.
- FAILED: stop presenting; `out.error` is valid until free.

`position_us` is the media clock. `frame_us` is the selected frame's PTS
or −1 if there is no picture yet. `buffered_until_us` is an estimate using
the maximum of queued sample ends and video PTS plus the latest cadence;
it is **not** a guarantee of contiguous data in both tracks. The first
picture defaults to a 1/24 s hold. Each tick advances all eligible pictures
and retains only the latest for painting. Thus `frames` counts advanced
pictures, not distinct physical display refreshes. `samples` counts actual
24 kHz mono samples consumed by the dummy sink; `peak` is the absolute
sample peak for that tick, not a device or microphone level. Interleaving
gaps can produce late packets; this small scheduler is not a device-clock
synchronizer, seek engine or adaptive streaming implementation.

## Bounds and checks

The owner adds a 128 KiB input ring and the poller uses 16 KiB transfers.
Presentation queues hold at most 48 frames, 12 MiB of queued picture bytes,
160 PCM records and 48,000 unconsumed mono samples. A partly consumed head
record can retain its already counted bytes. The current front image and
one in-flight copied item are additional to these queues. The lower layer's
4 MiB source budget, receive buffer, ring, process and channel bounds remain.
The owner must separately cap concurrent sessions.

Run these from the repository root under fresh monitor labels. These tests
use CPU Cairo image surfaces and locally synthesized inputs, never a display
or physical device. Sanitizer flags instrument the host, not the worker or
system libraries.

```sh
/usr/bin/python3 tests/monitor.py present-local taskset -c 0-2 sh media/incremental/presenter.sh
/usr/bin/python3 tests/monitor.py present-sanitized taskset -c 0-2 \
  env ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  sh media/incremental/presenter.sh -fsanitize=address,undefined -fno-omit-frame-pointer
```

Five cases cover both muxed formats on a monotonic wall clock, cancellation
at a 13-byte prefix, a paused full input queue and an active picture queue,
a 310,272-byte muted clip on a supplied clock, and asynchronous failure for
an incomplete final input. Both A/V fixtures hold the last red frame during
pause and starvation, then paint blue and consume quiet samples before the
final append. Each advances 48 frames, with 48,640 samples from AAC or
48,000 from Opus. These are fixture-specific checks, not site playback.
