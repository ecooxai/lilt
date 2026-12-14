# Synthetic codec-path probe

From the repository root, after the three isolated helpers have been
built, run the offline checks one at a time and inspect monitor flags:

```sh
/usr/bin/python3 tests/monitor.py codec-local taskset -c 0-2 sh media/codec_probe/check.sh
/usr/bin/python3 tests/monitor.py codec-san taskset -c 0-2 sh media/codec_probe/check.sh -O1 -fno-pie -no-pie -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
```

The test copies the active `lilt-dual`, `lilt-media` and `lilt-progress`
helpers beside a private test executable in ignored tmp/. It never
overwrites those builds. The sanitizer option applies to the C client
and the linked host sources, not to the isolated helpers. All content
is freshly synthesized using offline FFmpeg 4.4.2: two seconds of
96×64 red then blue video at 24 fps, paired with a 48 kHz 450 Hz tone
that changes to silence one second in. No device, display, remote input,
page script, credential or network is used.

A **sealed pair** must be accepted by the isolated dual-track assembler,
pass structural MSE validation, and produce real changing video frames,
advancing timestamps, audible-level synthetic PCM then quiet PCM through
the ordinary isolated media decoder. A **progressive pair** must additionally
play a red frame and nonzero samples before either stream has finished,
stall at the first segment boundary, and then resume through blue, quiet
PCM and EOS. Sample consumption is timed in memory only.

The probe checks whether the canonical audio type and the matching
audio-only declaration carried under a video media type are classified
as the same track role. It always exercises the canonical route, and
repeats progressive testing under any recognized alias. It does not
pretend that successful canonical decoding means the alias has been
advertised or that these tests are WPT subtests.

## Measured baseline, 2026-12-14 UTC, before MIME alias changes

Five expected-outcome groups passed (not five supported codecs).
At this checkpoint the audio-only declarations under `video/mp4` and
`video/webm` returned role 0, so the successful results below used
`audio/mp4` and `audio/webm` as appropriate. This records behavior of
the production pair paths, not an assertion about a codec library in
isolation or about playback of already-muxed arbitrary files.

| Audio and matching video | Sealed pair | Progressive pair |
| --- | --- | --- |
| MP4 AAC-LC (`mp4a.40.2`) + H.264 | PCM 4097 → 0 | 11,999 samples before EOF; 48,640 total |
| WebM Opus + VP9 | PCM 4092 → 0 | 11,348 samples before EOF; 48,000 total |
| WebM Vorbis + VP9 | PCM 4208 → 0 | Split constructor refuses Vorbis |
| MP4 Opus + H.264 | Isolated assembler refused | Split constructor refused |
| MP4 FLAC + H.264 | Isolated assembler refused | Split constructor refused |

Each accepted sealed pair produced 24 red then 24 blue frames. First
blue at 1,000,000 µs, quiet at 1,041,666 µs, last frame at 1,958,333 µs.
Progressive AAC-LC stalled at 499,999 µs with no more input, peaked at
4179, and reached 2,026,667 µs after the rest was appended. Progressive
Opus stalled at 472,834 µs, peaked at 4235 and reached 2,000,000 µs.
Both presented 48 frames with blue at 1,000,000 µs, and final PCM level
zero. PCM is mono 24 kHz signed 16-bit; the progressive AAC sample count
includes decoded padding and is not an encoded duration assertion.

The installed AAC encoder provided LC for the fixture. No genuine HE-AAC
(`mp4a.40.5`) or MPEG-2 AAC LC (`mp4a.67`) samples were verified here.
Do not infer those profiles from a successful AAC-LC test or relabel
the existing bitstream. The MP4 Opus and FLAC samples were separately
encoded and their MP4 tags (`Opus`, `fLaC`) and 48 kHz rates were confirmed
by FFprobe before testing. The isolated workers were unmodified.

### Reproducibility

Production helper SHA-256 digests for the normal baseline:

```
b49311685798541f9dd415bcb67016c5fe49d8a17c827d2541adbb30528a653e  lilt-dual
d46ae9be2f26f55cce02c658e61fe403a3b6723673d0634dbcc6bf1488d257c7  lilt-media
4ef8118b3f750d4fb12f6024bfd265761472182aa2f3a298fddea2d45c1bddd9  lilt-progress
```

Monitored normal run `codec-normal1436` including fixture generation and
test build: 3.579 s wall, 3.248 s CPU, 46.9 MiB peak sampled process-tree
PSS, +0.93 MiB shared artifact delta, zero alerts.
ASan/UBSan host repeat `codec-asan1437`: 5/5 expected outcomes, 4.931 s
wall, 4.438 s CPU, 55.0 MiB peak sampled PSS, +0.84 MiB shared artifact
delta, zero alerts.
