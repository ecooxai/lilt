# Virtual input studio

This native settings dialog is **off by default**. Enabling the studio never
grants a page permission. It does not request hardware permissions, record
the screen, play audio or share any selected file. A separate native prompt
can authorize generated colors and silence for one trusted local document.
This adapter alone is not a complete MediaDevices or WebRTC implementation.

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
- **Open video…** also accepts MP4 or WebM. **Open audio…** also accepts MP3,
  Ogg (including Opus), FLAC, M4A or the first audio track of MP4/WebM. Choose
  each source independently; an audio-only clip cannot drive the camera. No
  sound plays: the level meter shows the decoded samples. Codec availability
  depends on a trusted local FFmpeg executable. WAV and Y4M do not need it.
- Compressed inputs up to 16 MiB loop their first **8 seconds** at 320 × 180,
  15 fps (120 frames max) or 48 kHz mono PCM16 (384,000 samples max).
  Decoding happens once on a worker, never on the GTK thread. A failed choice
  leaves the previous track selected; closing or disabling cancels the job.
- The chooser accepts only regular local files. No URLs, symlinks, devices
  or playlists. For compressed sources the decoder receives an anonymous
  snapshot on stdin, not a filename. File signatures select a fixed demuxer.
  The allowlist is pipe only, plus the local cache wrapper for seeking in MP4;
  MOV external data references remain disabled. Output is an anonymous file
  with a fixed frame/sample limit. The child has an 8 s deadline, 2,073,600
  pixel decode limit, and on Linux 768 MiB address-space, 24 MiB file-size
  and 6 CPU-second ceilings. This is resource bounding, **not** a codec sandbox.
  Select trusted local clips only.
- Across all formats, retained tracks are at most about 22.3 MiB of video
  and 16 MiB of audio, excluding temporary decode buffers.

## Temporary virtual input permission

`media/grant.h` is the native, main-thread permission boundary. The browser
must first verify an enabled, trusted, top-level local-script document. The
adapter also requires a nonzero browser-issued document ID and an absolute
`file:///` URL with no authority, query, or fragment. It never reads the path.
Remote origins, even loopback, are ineligible. A pending file choice or a file
on **either** track disables all grants. Returning to generated sources does
not restore withdrawn permissions.

1. Keep a zero-initialized `LiltGrant` per tab. Only a deliberate native
   gesture may call `lilt_grant_prompt`. Never invoke it automatically from a
   script, a load or a media request. Both checkboxes start off. Cancel is
   the default; Allow remains unavailable until a generated input is selected.
2. Prompt into a temporary value. Its nested GTK loop can process navigation
   or closure. Verify that the same eligible tab, URL and document ID still
   exist before copying a grant. Retain no permission across reloads.
3. Recheck `lilt_grant_flags` before each script dispatch. Only send that
   result: 1 = pure blue, 2 = black, 4 = silence, 0 = denied. No paths,
   file contents, device IDs, camera pixels or real audio are transmitted.
4. Register `lilt_grant_watch` to stop synthetic tracks and withdraw existing
   child flags when Studio changes. Disconnect the watcher before its owner
   is freed. Call `lilt_grant_revoke` and stop tracks on explicit opt-out,
   script disablement, navigation, reload and close. Assign each fresh
   document a new ID. The exact URL digest and Studio revision are additional
   checks, not substitutes for document lifetime management.

## Build and verify

Compile media.c, source.c, clip.c and grant.c with GTK 3 and call
lilt_media_show(parent) from the GTK main thread.

Run these from the repository root, with an isolated X display for the GUI test:

    media/tests/run.sh
    xvfb-run -a -n 119 sh media/tests/grant.sh
    LILT_CORE_ONLY=1 media/tests/run.sh -fsanitize=address,undefined -fno-omit-frame-pointer

The compressed-clip tests also need FFmpeg with MPEG-4, VP8, AAC, Opus,
MP3, Vorbis and FLAC encoders. They generate synthetic inputs under tmp/:

    xvfb-run -a -n 110 sh media/tests/clips.sh
    LILT_CORE_ONLY=1 sh media/tests/clips.sh -fsanitize=address,undefined -fno-omit-frame-pointer

The original run.sh runner builds under build/. Set LILT_TEST_SCREENSHOT to an absolute PNG path
to capture only the native test dialog on a private test display. Input fixtures
are generated in C; no external media or real devices are required. The tests
inspect synthetic byte output, clip looping, actual dialog pixels, meter
movement, pause/reopen, invalid input rejection and cancellation on disable.

## Local video player

The browser may call **lilt_player_open** from trusted native file selection.
It accepts an absolute local path only. Do not call it from navigation, links,
page scripts or automatic downloads. For a user-activated, separately validated
local or loopback fixture, use **lilt_player_open_bytes** instead. Neither entry
point is a full web media engine, a streaming client or a YouTube, DRM or capture
implementation.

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

### Media handed to the player by the browser

**lilt_player_open_bytes(parent, bytes, mime, error)** accepts a complete, bounded
clip (12 bytes through 16 MiB). It verifies the exact video/mp4 or video/webm
MIME type and container signature. The player references the immutable GBytes;
the caller may unref it immediately. To pass only an already-open regular file
to the decoder, it creates an unlinked temporary descriptor before writing a
single byte. It never accepts a URL. A separate descriptor is used when
unmuting and when seeking, so the decoders never share the same file offset.

**Caller responsibility:** require an explicit user gesture. Independently
validate the source and any redirects, restrict to a trusted same-directory
local fixture or synthetic loopback HTTP fixture and enforce the input limit
during loading. The player cannot infer origin or permissions from decoded
bytes. It is not appropriate for arbitrary remote website content.

### Audio

Videos always begin muted. Click **Unmute** for optional local sound output.
Pause, stop, five-second seeks and mute affect both tracks. Stopping or closing
releases the sound device, cancels pending reads and terminates the dedicated
decoder subprocesses. Replay after stopping starts muted.

This feature needs SDL2 at runtime (not SDL3). It dynamically resolves the
[SDL2 audio interface](https://wiki.libsdl.org/SDL2/SDL_QueueAudio) on the first
unmute attempt. It does not require SDL headers or an audio server to build.
On older Linux toolchains where dlopen is not provided by libc, link -ldl.
Nothing opens a hardware input device. Without SDL2, a usable output sink or a
suitable track, video remains available in silence.

A second pipe-only FFmpeg process decodes audio to mono 24 kHz signed 16-bit PCM.
For each displayed frame the player supplies exactly 1,000 samples (1/24 s).
The queue applies backpressure at two blocks and remains below three blocks;
this limits software lead, not speaker or device latency. This is not an
audio-master clock or a hardware lip-sync measurement.

The normal **media/tests/player.sh** test exercises both file and byte entry
points. **media/tests/player-audio.sh** uses a generated H.264/AAC clip with
tone/silence/tone markers, checks PCM peaks at start, middle and after seek,
and verifies frame-to-block pairing, pause, mute, stop and replay. Both scripts
force SDL2 dummy output when testing. The audio test explicitly refuses to
open an output device if the selected driver is not dummy. Limit pixel checks
to the test's own synthetic GTK window.
