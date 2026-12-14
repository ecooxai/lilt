# WebM incremental feasibility test (not a production capability)

Run from the project root on the Linux isolated media build, with local
verified headers available to the decoder build scripts:

```sh
/usr/bin/python3 tests/monitor.py codec-webm taskset -c 0-2 sh media/codec_progress/check.sh
```

One offline comparison, using the synthetic tracks from `media/codec_probe`.
The script copies stock helpers under ignored tmp/ and builds one **test-only**
candidate from the incremental worker source, changing just the WebM audio
codec set from Opus to Opus or Vorbis. The sandbox, limits and wire checks
are unchanged. The script deliberately checks that this exact baseline is
present before testing. No project build product is replaced, no browser
MIME policy is changed and no display, speaker or capture device is opened.

The C harness calls the ordinary dual-track assembler and sealed decoder,
then opens internal incremental role decoders directly. It withholds all
but the first whole cluster until the worker requests more input, supplies
the next two clusters, again waits for demand, then supplies the remaining
bytes and signals EOF. It checks actual center pixel colors, per-track
monotonic timestamps, signed 24 kHz mono PCM peaks and silence, not just
success status or advertised MIME strings.

## Results (2026-12-14 UTC, FFmpeg 4.4.2)

Both stock sealed clips yielded 24 red and 24 blue frames with the first
blue at 1 s; PCM peak sampled at the ninth versus 37th frame was 4086 → 0
for Opus and 4208 → 0 for Vorbis. Stock **progressive** Vorbis failed for
both the audio-only and the remuxed stream. Opus remained working.

Cumulative counts below are frames/samples for muxed rows and samples for
audio-only rows. "Continued" still precedes the final input and EOF.

| Decoder / input | Prefix | Continued | EOF |
| --- | ---: | ---: | ---: |
| Stock and candidate, VP9 alone | 13 | 39 | 48 |
| Stock and candidate, Opus alone | 11348 | 35348 | 48000 |
| Stock and candidate, VP9+Opus | 12/11348 | 36/35348 | 48/48000 |
| Candidate, Vorbis alone | 11536 | 35152 | 48480 |
| Candidate, VP9+Vorbis | 13/12048 | 37/36176 | 48/48480 |

Both muxed candidates turned blue at 1,000,000 µs; peak PCM reached 4235
(Opus) and 4208 (Vorbis) before EOF, then dropped below 100 at 1,012,833
and 1,007,667 µs respectively. Last audio record PTS was 1,999,333 and
2,022,333 µs respectively, not the end time of the last sample.

Monitor `codec-stream1443`: 3.328 s wall / 3.183 s CPU including fixture
generation and compilation; peak sampled PSS 46.9 MiB, peak individual RSS
64,256 KiB; shared artifact delta +0.66 MiB, 2.344 MiB written, no flags.

## Remaining scope

This shows **decoder feasibility**, not end-to-end support. Production
`lilt_split_new` still disallows Vorbis; the WebM timeline scanner only
calculates Opus audio durations. Do not apply Opus TOC timing to Vorbis:
Vorbis uses variable overlapping blocks and setup data. Reconcile the
nonzero initial timestamp and 48,480 decoded sample count with presenter
clocks and padding, then test synchronized split and muxed pause, seek,
starvation, replay, cancellation and in-app behavior before advertising
progressive Vorbis. Do not infer public site, hardware or WPT results.
