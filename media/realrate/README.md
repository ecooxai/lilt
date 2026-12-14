# Real-clock VP9 + Opus presentation gate

This is a synthetic 720p decode/presentation test. It is **not** a site
playback test, an on-screen FPS number, or a physical speaker benchmark.
No display, network, public content, credentials, SDL backend or physical
device is involved. The regular replay controller advances a memory-only
timed PCM sink; software decodes real VP9 pictures and real Opus samples.

## Run

Run each gate separately from the repository root on a Linux build host
after building the ordinary isolated decoder (make test-build).
Review the monitor summary before advancing.

```sh
/usr/bin/python3 tests/monitor.py rr-local taskset -c 0-3 sh media/realrate/check.sh
/usr/bin/python3 tests/monitor.py rr-san taskset -c 0-3 env ASAN_OPTIONS=quarantine_size_mb=32:detect_leaks=1 sh media/realrate/check.sh -O1 -fno-pie -no-pie -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all
```

All generated files are in a new ignored tmp/realrate/run.* directory.
To profile the runtime without fixture creation and compilation, replace
the example directory below with the one printed by the normal gate.

```sh
/usr/bin/python3 tests/monitor.py rr-runtime taskset -c 0-3 sh -c 'cd tmp/realrate/run.EXAMPLE && timeout 21 ./verify'
```

The host harness, replay, timeline, queues and IPC client are instrumented
in the sanitizer run, not the isolated process. The ASan quarantine is
limited to 32 MiB because queued HD pictures churn several hundred MiB per
pass. The default test builds use the ordinary isolated worker flags. No
production executable is replaced.

## Bounded 720p controller

The original worker rejected this clip at its 640×360 gate. This gate uses
the actual build/lilt-progress worker and compiles the host side from the
same production sources. It does not apply test-only changes to the decoder.

- Bounded progressive dimensions are 1280×720. The host validates each
  header, dimensions and exact byte count before growing a reusable event
  buffer only to the necessary size. An audio-only stream no longer
  reserves a video payload. A full BGRA payload is 3,686,400 bytes.
- Preserve the 4 MiB combined input limit, 128 KiB rings, 12 MiB pending
  picture budget, CPU limits, confined I/O and codec list. At most three
  whole HD frames fit in that queue. This budget is not a process memory
  cap: the front image, event, a blocked delivery, the retained seek
  picture, codec buffers and compressed data also use memory.
- No keyframe index, hardware acceleration, network throughput model or
  adaptive bitrate switching. A backward seek starts a fresh decoder
  from retained bytes. Seek time still depends on how much must be decoded.

## Test and measured Linux evidence (2026-12-14 UTC)

FFmpeg 4.4.2 generated six seconds of moving test chart with a large red,
green then blue center square. A 450 Hz tone is muted for the middle two
seconds. Target VP9 1.8 Mb/s, actual container 1.529 Mb/s, 1,146,566 bytes,
144 video packets at 24 fps, 301 Opus packets, 30 WebM clusters. The
initial fixed-cluster-count assumption failed: the third cluster ended
at only 434.5 ms. The revised test selects its stops by parsed presentation
time, not a fraction of bytes or an assumed number of clusters.

- Feed 8 KiB spans, withhold later input until the decoder genuinely
  needs more bytes, then finish. At 327,680 bytes the presenter had
  advanced 35 frames and 35,348 PCM samples. At 851,968 bytes it reached
  105 frames and 105,428 samples. At EOS: 144 frames / 144,000 samples.
- Tick against a monotonic wall clock every 16 ms. In the initial and
  independent runtime-only runs, all 144 picture timestamps were seen;
  48 frames per center color and 144 successive chart hash changes
  including the first. Measured PCM peaks for the three windows:
  4086 / 0 / 4097. First visible buffer at 48.14 and 80.09 ms respectively,
  then 6.080 s through EOS including intentional input stalls, or 23.68
  distinct buffers/second. This samples CPU-backed frames before compositing.
- On a fresh session, seek while paused to 2.75 s then 0.50 s before
  final append, hold, queue a 5.50 s seek beyond supplied input, supply
  the missing suffix, resume to EOF and seek back to 2.50 s. All four
  landed on the exact 24 kHz sample cursor without playing catch-up
  samples. Color and resumed PCM were checked. Seek latency ranged
  138–1103 ms across the two runs. Peak owner tick was 9.44 ms.

Monitor `rr-wall1526`: 14.181 s wall / 9.541 CPU seconds including fixture,
builds, baseline and playback, sampled PSS peak 136.7 MiB, +1.87 MiB shared
artifact delta and 5.344 MiB writes. Runtime-only `rr-runtime1527`:
9.491 s wall / 4.314 CPU seconds including the four seeks, sampled PSS
peak 27.9 MiB, maximum individual RSS 40,704 KiB, 0.004 MiB writes.

The initial run's median host idle was 83.55%; during steady playback
the one-second process-tree samples were about 19–29% of one CPU and
26–28 MiB PSS. These are sampled synthetic workload observations, not
controlled comparisons. During the runtime-only repeat median host idle
fell to 0.9% (test median 26% of one CPU). The host ASan/UBSan run
`rr-san1528` passed all assertions and reported no sanitizer errors. It
took 23.016 s wall / 18.665 CPU seconds including generation, compilation
and seek tests, 139.2 MiB sampled peak PSS, +2.24 MiB shared artifact delta,
7.785 MiB writes. Its sole monitor flag was 10 s of host CPU saturation
by other workloads: median host idle 0.7%, test median 36.9% of one core,
peak 127.1% including encoding. No memory or disk flags. Timing under
contention must not be used as an isolated performance benchmark.
