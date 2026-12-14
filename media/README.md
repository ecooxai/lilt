# Virtual input studio

This native settings dialog is for **local preview**. It is off by default. It
does not request hardware permissions, record the screen, start an audio output
device or make any stream available to page scripts. No browser WebRTC or
MediaDevices support is implied.

Enable **Use virtual inputs** to start with solid blue and silence. Choose
**Dark** for black frames or choose a local file. The meter shows the peak of
the mono PCM samples in each 50 ms window. **Done** retains the sources in
memory for the current process. Reopening restarts playback. Turn off the
switch to clear both tracks; switching back to a generated source also discards
the corresponding file. No path is written by this module to a preference file.

- Camera: RGB at 320 × 180. YUV4MPEG2 (.y4m), progressive 8-bit planar 4:2:0,
  1–60 fps, up to 1920 × 1080, 135 frames and 192 MiB of input. Conversion
  uses BT.601 limited range and preserves aspect with black bars. The local
  preview refreshes at most 20 times per second; file frame selection uses the
  source frame rate. Solid colors have no periodic redraw.
- Microphone: 48 kHz digital silence or .wav, RIFF PCM16 mono/stereo,
  8–96 kHz, ≤16 MiB of sample data. Stereo is downmixed to mono.
- The native chooser accepts local, regular files. Arbitrary playlists, URLs,
  symlinks and devices are not accepted. The decoder runs on a worker thread
  and closes the file after reading it. It never launches an external player.
  The decoded video and audio are bounded to about 22.3 MiB + 16 MiB retained
  at the largest supported clip sizes, excluding temporary decode buffers.

## Build and verify

Compile media.c and source.c with GTK 3 and call lilt_media_show(parent) from
the GTK main thread. A future page-facing adapter must gate access separately
on secure-context checks and explicit, origin-scoped permission. The settings
switch itself never grants permission.

Run these from the repository root, with an isolated X display for the GUI test:

    media/tests/run.sh
    LILT_CORE_ONLY=1 media/tests/run.sh -fsanitize=address,undefined -fno-omit-frame-pointer

The runner builds under build/. Set LILT_TEST_SCREENSHOT to an absolute PNG path
to capture only the native test dialog on a private test display. Input fixtures
are generated in C; no external media or real devices are required. The tests
inspect synthetic byte output, clip looping, actual dialog pixels, meter
movement, pause/reopen, invalid input rejection and cancellation on disable.

## Local video player

The browser may call **lilt_player_open** from trusted native file selection.
It accepts an absolute local path only. Do not call it from navigation, links,
page scripts or automatic downloads. It does not provide HTML video, YouTube,
streaming, audio output, DRM or media capture. No capture or sound device is used.

- Requires a trusted FFmpeg executable on PATH with MOV, Matroska and the relevant
  video decoder. Builds use only C and GTK 3; there is no dependency on browser
  engines or on the FFmpeg development headers.
- Plays WebM and fast-start MP4. A strict pipe-only input policy means MP4 files
  with metadata at the end may not be readable. Clip size limit 256 MiB, decoder
  pixel limit 8,388,608, output duration up to five minutes. Fixed video surface
  640 × 360, 24 fps. Pause suspends frame reads. Stop and closing the window
  detach the reader and terminate its dedicated decoder. Five-second relative
  seeks restart decoding from the beginning; later seeks can take time.
- Reads one checked, regular local file through the subprocess's standard input.
  No shell, path in decoder arguments, network protocols, playlist demuxer,
  MOV external references, or user-provided FFmpeg options. The browser keeps two
  raw frame buffers per active player and performs asynchronous reads only
  during playback. FFmpeg uses additional decoder memory. These controls are
  not an OS sandbox; use a patched FFmpeg and trusted local media.
- On an isolated GTK display, run **media/tests/player.sh** from the repository
  root. It generates two synthetic six-second red, blue and green sequences
  (libx264 MP4 and libvpx-vp9 WebM), then tests actual widget pixels, pause,
  stop/replay, forward seek, EOF and malformed/nonlocal inputs. The test
  fixtures are build/media-player/fixture.mp4 and build/media-player/fixture.webm.
