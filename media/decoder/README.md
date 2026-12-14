# Isolated local HTML decoding (Linux checkpoint)

This optional build target is a **single-job C11 process** linked to the
installed Ubuntu FFmpeg shared libraries. It is not an FFmpeg command line,
browser engine, remote-media loader or privilege broker. The tested target is
Ubuntu x86-64 with a verified, matching developer-header set. No system
installation, global changes, network fetch or PATH search occurs in build.sh.

## Integration and operation

Run `sh media/decoder/build.sh --available` before opting into this target.
A successful check allows `sh media/decoder/build.sh build/lilt-media`.
Compile media/inline_video.c and media/player.c with `-DLILT_MEDIA_ISOLATED`,
and put **lilt-media next to each executable** using them. Rebuild both
objects when changing build modes. The helper path is resolved from the
current executable, never from a document, cwd, PATH or environment override.
An isolated build does not fall back to another decoder at runtime.
Without this compile flag, the existing FFmpeg CLI implementation remains
available for trusted local fixtures but does not provide this boundary.

Only the inline bytes API and its HTML Shift+click pop-out use this worker.
Explicitly user-picked native player files and the virtual-input preview
remain separate. No page may choose a path or command line. The caller must
still validate the source and require a user gesture. This is not a reason
to enable remote scripts, automatic playback, arbitrary media, or real inputs.

- A separate child handles each metadata probe, video run or opted-in audio
  run. Its only content input is the existing anonymous stdin snapshot.
  The child has a minimal environment. The system dynamic loader initializes
  trusted libraries **before** confinement, but caller bytes are not read
  until all limits, parent-death handling, no-new-privileges and the Linux
  seccomp syscall allowlist are installed. A setup failure exits immediately.
- The allowlist permits reads on fd 0, writes to the per-job pipe on fd 1,
  bounded non-executable anonymous allocation, time, thread identity, affinity,
  futex and process exit operations. No path opens, sockets, file creation,
  device calls, thread creation, exec or subprocess launch. No GUI or audio
  hardware. There is no on-disk image or sound output.
- A custom memory AVIOContext implements bounded reads and seeks, including
  ordinary MP4s with a trailing index. Only MOV/MP4 or Matroska/WebM demuxers
  are selected. External references and all external protocol opens are
  disabled. The decoder allowlist covers H.264, MPEG-4 Part 2, VP8/VP9 and
  AAC, Opus, Vorbis, MP3 and FLAC, not DRM, MSE or adaptive streaming.
- Up to 16 MiB input, 8 streams, 65,536 packets and decoded frames, 5 minutes
  on the normalized 24 fps timeline, input up to 2,073,600 pixels and 2048
  per axis, 1280 × 720 output maximum. 24 kHz little-endian mono signed PCM
  only after user unmute. For two-track clips the worker looks ahead at up
  to 1,024 packets and 16 MiB of payload in the existing demux pass, keeping
  only packets for its own stream and counting them toward the same total.
  It compares the first video and audio presentation timestamps (DTS or zero
  if absent), accounting for first-packet skip or codec padding, to establish
  a shared origin. At most ±5 s of initial skew is accepted. If either track
  is absent from the prefix, each decoder uses its own zero-based clock.
  See the [dual-track tests](../dual/README.md). This is still a simple
  fixed-rate clock: edits, midstream discontinuities, drift and arbitrary
  track lengths are not handled.
- Per-child limits: 768 MiB virtual memory, 8 MiB stack, CPU 4 s for probing
  or 90 s for decoding, 8 s/900 s wall-clock watchdog respectively, no core
  or regular-file writes. Parent-side frame timeouts, bounded pipe backpressure,
  termination on seek/cancel/stop and cleanup on parent death remain active.
  Pausing over 15 minutes requires reopening the clip. A single-use process
  exits via _exit after one job, releasing its complete private address space.

This is a defensive prototype, not a complete security evaluation. The
checkpoint pins old runtime libraries already present on the test machine;
do **not** deploy them to browse untrusted content.

## Reproducing the offline header tree

Source package: Ubuntu Jammy ffmpeg 7:4.4.2-0ubuntu0.22.04.1, amd64.
The existing libavformat58, libavcodec58, libavutil56, libswscale5 and
libswresample3 runtime packages must all exactly match. Obtain the
corresponding five developer packages **separately**, via the distro's
authenticated package index; the build performs no downloads. Use a new,
empty ignored directory and verify each archive before unpacking. Example
from the project root on a matching development host:

```sh
set -eu
root=$PWD
mkdir -p tmp
work=$(mktemp -d "$root/tmp/av-dev.XXXXXX")
cd "$work"
v=7:4.4.2-0ubuntu0.22.04.1
for p in libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev; do
    apt-get download "$p=$v"
    deb=$(find . -maxdepth 1 -name "${p}_*_amd64.deb" -print -quit)
    hash=$(apt-cache show "$p=$v" | awk '/^SHA256: /{print $2;exit}')
    echo "$hash  $deb" | sha256sum -c -
    dpkg-deb -x "$deb" unpacked
done
test ! -e "$root/tmp/lilt-av-headers"
cp -a unpacked/usr/include "$root/tmp/lilt-av-headers"
cd "$root"
sh media/decoder/build.sh --available
```

In addition to the archive SHA-256 checks, the build verifies a fixed
SHA-256 manifest digest over all header filenames and contents in C locale,
and rejects nonregular files/symlinks. No header, archive or library binary
is vendored or committed. Only system shared libraries are linked.

## Attribution and verification

FFmpeg (libavformat, libavcodec, libavutil, libswscale, libswresample) is
provided by its contributors. Core code is generally LGPL-2.1-or-later;
these Ubuntu binaries are GPL-enabled (GPL-2.0-or-later, with additional
terms for individual components as itemized by the distributor). All five
runtime packages share the same copyright/license manifest at
`/usr/share/doc/libavformat58/copyright`, SHA-256
`ac095d4273d9245bb1ecbcb4d9c18d60504f07736e31ab3a0162a2adb2ba7915`.
Review the actual package notices, corresponding source and licensing
obligations before any redistribution. No product license or release is
implied by this internal build.

On a machine where the helper has already been built:

```sh
sh media/tests/isolated.sh
xvfb-run -a -n 114 sh media/tests/player.sh -DLILT_MEDIA_ISOLATED
xvfb-run -a -n 114 sh media/tests/player-audio.sh -DLILT_MEDIA_ISOLATED
```

The first command verifies frame/clock/seek and SDL dummy audio, and reads
only the test's own workers' status while blocked on synthetic output. It
confirms a new seccomp filter, no-new-privileges, one thread and cleanup on
closing the output. Running with sanitizer flags instruments the parent
test code, **not** the confined worker or the prebuilt system libraries.
