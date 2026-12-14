# Bounded segmented video (C11)

This is a **single, muxed source buffer**, not a complete Media Source
Extensions implementation. Callers deliver byte chunks, in order, associated
with one authorized local document. No paths, network access, web APIs, media
devices, codecs or implicit playback are implemented here. Nothing becomes
playable until the stream ends successfully. A working local fixture is not
evidence of YouTube or other site playback.

## Integration

- The isolated script worker may include `media/mse/types.h`, which is
  dependency-free apart from the standard C library. Its
  `lilt_mse_type_ok(type)` predicate checks a NUL-terminated declaration,
  **not** the contents of a file. Reject embedded NUL at the wire boundary.
- Link `media/mse/mse.c` into the host with the existing GIO/GLib flags.
  Call `lilt_mse_new(type, &err)` once per stream, then
  `lilt_mse_append(b, data, count, &err)` for each byte span. The host must
  validate lengths, ownership and authorization independently of the sender.
  Append copies each span; callers can discard or mutate their source.
- `lilt_mse_size(b)` and `lilt_mse_segments(b)` expose byte count and completed
  media units, **not** buffered time ranges. A pending unknown-length WebM
  cluster completes on the next segment-level boundary or successful end.
- `lilt_mse_end(b, &err)` validates the last boundary and seals the buffer. Its
  returned `GBytes *` transfers a full reference to the caller without another
  full copy. The result remains valid across reset and free.
  `lilt_mse_mime(b)` returns the normalized static string `video/mp4` or
  `video/webm`. The caller can pass the result and MIME to the existing
  **isolated** LiltVideo worker, only after separately checking playback
  authority and user interaction. Never enable remote scripts or fetch media
  on the basis of a type string or this parser's success. Never route page
  bytes to the direct local-file player.
- This API is synchronous and single-owner. Each `lilt_mse_reset(b)` discards
  the entire pending/sealed buffer and accepts a new initialization segment
  of the same type. It does not release a caller's prior byte reference or
  cancel a decoder: those are caller responsibilities. Dispose with
  `lilt_mse_free(b)` on document change, navigation or closure.

## Supported subset and limits

One `video/mp4` (avc1/avc3 with optional AAC-LC mp4a.40.2), or one
`video/webm` (vp8/vp9/vp09 with optional Opus or Vorbis). The codecs parameter
may be omitted. This limited parser checks codec declaration syntax but does
not verify actual codec/profile support inside the media. Demuxing, sample
decoding, dimensions and timing belong to the isolated process, which may
reject an otherwise well-framed stream. There is no encrypted media or key
handling.

- ISO BMFF: `ftyp`, then one `moov` containing `trak` and `mvex`, then one or
  more `moof`/`mdat` groups. A `moof` needs `mfhd` and `traf`. Specific bounded
  index/metadata boxes are also accepted. No unfragmented MP4, open-ended
  boxes or concatenated initialization segments.
- WebM: EBML header with WebM DocType, Segment, Info and Tracks, then
  timestamped clusters with SimpleBlock or BlockGroup. Unknown-size Segment
  and Cluster are supported. Boundaries are parsed from EBML headers, never
  by searching compressed frame bytes.
- Chunks may split any header or content byte. Each cursor advances over
  whole structural units; incomplete prefixes wait for the next append.
  Payload bytes are not copied between successive parser passes. The buffer
  grows geometrically from 4 KiB up to 16 MiB. Limits: 255 ASCII type bytes,
  65,536 nonempty appends, 65,536 parsed units and 4,096 direct children per
  inspected header. The host should cap aggregate staged streams separately.
- Quota failure (`G_IO_ERROR_NO_SPACE`) leaves prior data intact. Incomplete
  end (`PARTIAL_INPUT`) can be resumed. A structural failure (`INVALID_DATA`)
  or a successful end requires reset before reuse (`CLOSED`).
- No adaptive bitrate switching, out-of-order timestamps, cross-track
  synchronization, live delivery before end, separate audio buffers,
  seek-range eviction, SourceBuffer events, EME or DASH manifest loader.

## Reproducible local gate

Use the project root with an **already built** `build/lilt-media`. Pick unique
monitor labels. Review any monitoring alerts before running the next step.
The test script uses only generated red/blue and tone/silence fixtures.
No X server, microphone, camera or physical sound output is used.

```sh
/usr/bin/python3 tests/monitor.py mse-check taskset -c 0-3 sh media/mse/check.sh
/usr/bin/python3 tests/monitor.py mse-sanitized taskset -c 0-3 \
  env ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  sh media/mse/check.sh -fsanitize=address,undefined -fno-omit-frame-pointer
```

Artifacts stay in ignored `tmp/`. The suite checks MIME policy, both quotas,
single-byte append, incomplete end/recovery, reset, immutable output,
and actual framed video and PCM from the confined decoder after varying
chunk sizes. It observes both colors in order, changing PCM peaks, monotonic
PTS, EOF and a seek into the blue half at 1.5 seconds. The normalized frame
count can differ from source frames because fragmented MP4 audio priming
affects the presentation timeline. Sanitizers instrument the buffer, client
and tests, not the prebuilt worker or external libraries.
