# Timed synthetic Vorbis replay gate

Run from the repository root after building the ordinary isolated media
helpers on Linux with the offline, verified development headers available.
Run one command at a time and review resource-monitor flags.

```sh
/usr/bin/python3 tests/monitor.py vorbis-local taskset -c 0-2 sh media/vorbis/check.sh
/usr/bin/python3 tests/monitor.py vorbis-san taskset -c 0-2 sh media/vorbis/check.sh -O1 -fno-pie -no-pie -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
```

The test builds its host harness below ignored tmp/ and copies the current
isolated assembly, decode and incremental helpers from build/. It does not
replace the production executables. Sanitizers cover the C host including metadata, not the child
codecs. All input is generated offline. No physical device, sound output,
display or live network input is involved.

## What this proves

Two test groups, Vorbis and Opus, each pair VP9 with the respective audio
track. First an ordinary isolated sealed decode verifies 24 red frames,
24 blue frames and early PCM versus late quiet PCM. Then split and muxed
playback run through the real incremental decoder, presenter and replay
controller. A supplied monotonic clock advances in 16 ms steps; this is not
a frame-rate or wall-time benchmark. The sink consumes actual decoded
samples in memory. Each replay stalls after one cluster, holds on pause,
resumes before EOF, seeks to 250 ms while paused and 1.25 s while open,
ends after the last bytes and seeks back to 500 ms after EOS. The harness
checks the rendered pixel, sample cursor and silent catch-up on all seeks.

The coded range scanner accepts one common Xiph-laced two-mode Vorbis
profile. It checks the identification, comment and setup header signatures
and exact mode suffix. It does not parse codebooks or validate arbitrary
Vorbis setup packets. A priming packet contributes no PCM. Thereafter the
sample increment is (previous block size + current block size)/4, not the
Opus TOC. A discontinuity over the WebM 1 ms tick is not repaired. Unknown
setups remain unsupported by the metadata parser. Decoding remains isolated.

## Measured Linux run (2026-12-14 UTC)

| Vorbis mode | First coded intersection (µs) | Frames/samples at first stall | At third cluster | End |
| --- | ---: | ---: | ---: | ---: |
| Split | [3000,484333) | 12 / 11536 | 36 / 35152 | 48 / 48480 |
| Muxed | [3000,505333) | 13 / 12048 | 37 / 36176 | 48 / 48480 |

Both turned blue at 1 s. Quiet PCM was observed at 1.027667 s (split)
and 1.038 s (muxed). First stall peak was 4208. FFprobe independently
reported the first decoded audio block at 3 ms (576 source samples),
last at 2002 ms (1024 samples). The sample clock ends at 2.023 s:
3 ms lead plus 48,480 samples at 24 kHz. The coded audio endpoint
is 2.023333 s from WebM's millisecond timestamps; the common range
ends at the shorter video endpoint 1.999667 s. Opus control yielded
48 frames and 48,000 samples in both paths. Do not report these
results as general browser compatibility, a public video-site test,
audible device playback or a WPT score.

Normal `vb-run1508`: 2/2 groups, 5.328 s wall / 4.539 s CPU, sampled PSS
peak 8.9 MiB, individual maximum RSS 64,512 KiB, +1.05 MiB shared artifact
delta, 4.094 MiB writes. Host ASan/UBSan `vb-san1509`: 2/2, 7.129 s wall /
6.189 s CPU, 60.2 MiB sampled PSS, 64,256 KiB individual maximum RSS,
+1.46 MiB shared artifact delta, 7.086 MiB writes. Neither run raised
monitor alerts. Sampled PSS can miss short peaks.

Private staged regression `vb-regress1509`: codec probe 5/5 expected
outcomes, split tests 4/4 and raw incremental candidate test passed in
7.128 s wall / 5.858 s CPU. 44.2 MiB peak sampled PSS, +0.21 MiB artifact
delta, 1.152 MiB writes, no alerts.
