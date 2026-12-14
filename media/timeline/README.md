# Coded media timeline

This is a bounded, stateless, CPU-only metadata reader for the synthetic
fragmented clips used by Lilt. It does not decode media or call FFmpeg.
It reports **coded presentation intervals**, not proof that a payload
decodes, an estimate based on byte counts, a duration claim, or evidence
of playback on a live service. The separate decoder verifies the media.

## Using it

Compile `media/timeline/timeline.c` with the GLib include flags. Pass the
borrowed bytes and length from `lilt_mse_prefix` after successful append,
or the bytes from a sealed buffer, to `lilt_timeline_scan`. Do not retain
the borrowed input across calls to the MSE buffer. Its length may include
a trailing partial box or cluster. Only whole matching moof/mdat units
or whole finite clusters contribute samples. Empty input (including reset)
is valid and clears all ranges. An unsupported result returns FALSE and
clears the entire snapshot, not a possibly misleading partial success.
The caller should cache snapshots per source/generation and length, and
invalidate on mutation or reset. A scan is linear in bounded metadata and
sample counts; it isn't an append-only index. Do not rescan on each JS
getter call or synchronously on each tiny append.

`tracks` bit 1 identifies video and bit 2 audio. `video`, `audio`, and
`buffered` are sorted half-open intervals in integer microseconds.
`buffered` is the single track's ranges or the intersection of both.
The standalone `lilt_ranges_window` shifts then clips normalized ranges;
`lilt_ranges_intersect` combines the normalized ranges from independent
sources. Either supports an output aliasing an input and returns empty
on error. These operations model only the range arithmetic, **not**
sample-level append-window filtering, eviction, duration extension at
end-of-stream, or the full MSE coded-frame processing algorithm.

No heap allocation, no recursion, no payload copies. Per scan: 4 MiB
input maximum, 16,384 metadata visits (including repeated header visits),
8,192 samples, at most one video plus one audio track, 64 disjoint ranges
per result and timestamps up to 24 hours. Outside these bounds the sample
timeline is unavailable. The worker's own document/CPU limits still apply.

## Supported forms and exclusions

* Fragmented MP4: avc1 video or mp4a audio sample entries. Uses mdhd clock,
  trex/tfhd defaults, tfdt start and trun sample durations, sizes and flags.
  Requires default-base-is-moof, one trun per traf and explicit sequential
  offsets fully covering the associated mdat. A new video range must start
  at a sync sample. No nonzero composition offsets, edit lists, encryption
  handling, overlapping or reordered runs. Our H.264 fixtures omit B-frames.
* WebM: 1 ms tick, Segment known or unknown length, **finite** Clusters;
  VP8/VP9 SimpleBlock with DefaultDuration or Opus with packet TOC,
  CodecDelay and positive DiscardPadding in the final audio BlockGroup.
  Uses signed relative block time and absolute cluster time. Adjacent
  endpoints within 1 ms merge to account for block timestamp quantization.
  Video restarts after a gap must be marked keyframes. No lacing, invisible
  blocks, track scales or offsets, content encodings, or general BlockGroup
  dependency/duration support. Opus timestamps use the exact 6.5 ms delay in
  the fixture, not FFprobe's rounded 7 ms. Thus a track may not end at the
  nominal two-second mark.
* Vorbis overlap durations are supported only for a common two-mode
  Xiph-laced short/long setup suffix (mapping 0 then 1), 8–48 kHz, no
  timestamp discontinuities. The initial priming packet has no coded
  PCM range. Setup suffix recognition is not codebook validation.
* Upstream structural MSE validation is required. This is neither a general
  media validator nor a codec/DRM support check. It cannot handle arbitrary
  adaptive media, discontinuous presentation periods or replacement edits.

## Reproduction

From repository root, with synthetic fixture tools FFmpeg/FFprobe 4.4.2,
C11 compiler, GLib and GIO development headers:

```sh
/usr/bin/python3 tests/monitor.py tl-local taskset -c 0-2 sh media/timeline/check.sh
/usr/bin/python3 tests/monitor.py tl-san taskset -c 0-2 sh media/timeline/check.sh -O1 -fno-pie -no-pie -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
```

Review monitor flags between runs. Tests generate the existing MP4/WebM
muxed and independent fixtures under ignored tmp only; no display,
device or network. Nine groups assert all 17-byte prefix steps (including
partial payloads), exact full and intermediate ranges, independent FFprobe
packet count and first/last PTS checks, seal, reset and reappend, shifted
paired intersections, clipping, a real missing middle MP4 fragment, and
range/byte quotas. The expected fixture timings reflect this FFmpeg build;
different encoders or versions may change packetization and priming.

Observed common range at first complete unit → sealed (microseconds):

| Fixture | First | Sealed |
| --- | --- | --- |
| segments.mp4 | [0,521403) | [0,2021333) |
| segments.webm | [7000,474500) | [7000,2001000) |
| video.mp4 | [0,500000) | [0,2000000) |
| audio.mp4 | [0,512000) | [0,2021333) |
| video.webm | [0,541667) | [0,1999667) |
| audio.webm | [0,474500) | [0,2001000) |
