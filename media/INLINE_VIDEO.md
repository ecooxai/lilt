# In-page frame decoder

The backend in inline_video.c accepts GBytes only. It never accepts paths, URLs
or commands. The **caller** must authorize the source and user gesture before
decoding. Use only trusted local or loopback fixtures. For the optional
Linux confined worker, exact build requirements and limits, see
[decoder/README.md](decoder/README.md). Neither mode enables remote media.

## Integration

Compile inline_video.c with the project's existing GIO/GLib flags. No display,
GTK context, sound device or media input is needed. Use a dedicated worker:

1. Open a complete immutable GBytes clip with MIME video/mp4 or video/webm.
   The decoder takes a reference. Open runs a bounded metadata probe.
2. Each next call writes one LiltFrame into the supplied struct and returns
   1, 0 for EOF or -1 on error. Copy its pixels before another next, seek or
   free call if the UI needs them. Store one or two frames, not the full clip.
   Output is native-endian Cairo RGB24 (4 bytes per pixel). Timing is normalized
   to a 24 fps presentation grid, not the source's original variable frame rate.
   Presentation starts at zero. Schedule against monotonic time, not decode speed.
3. Seek uses relative microseconds. The subsequent read starts on the first
   normalized grid point at or after the target. Seeking restarts decoding and
   trims earlier frames; on long or expensive clips it may hit a timeout.
   Duration is container metadata in microseconds, or -1 if unknown.
4. To interrupt playback, call lilt_video_cancel from a second thread while
   the instance is still alive. Cancellation is terminal. Wait for the
   single owner to return, then free; never race free against another call.

## Scope and bounds

In the portable build without LILT_MEDIA_ISOLATED, the implementation
uses installed ffprobe and ffmpeg subprocesses with fixed arguments, not
direct libavcodec linking. It feeds an anonymous memory descriptor on Linux,
or an unlinked temporary file, through a restricted pipe-only protocol. No
shell or input file path, user-controlled flags, network demuxer, playlist
or external MOV tracks. Requires fast-start MP4 or pipe-readable WebM.
By default only video frames are decoded. The inline player requests the new
optional companion PCM stream only after an explicit user unmute action.

- Input ≤16 MiB. Max 2,073,600 source pixels (2048 per axis). Output ≤1280 × 720.
- 7,200 frames (five minutes). Eight-second deadline per probe or frame read.
- One video child plus one optional PCM child, each with 32 MiB single-allocation limit; Linux child address
  space capped at 768 MiB. Output backpressure is bounded by an OS pipe.
  Early close terminates the child. This is not a hostile-media security boundary.

Run media/tests/inline-video.sh to build and generate two synthetic clips.
For sanitizer checks, pass -fsanitize=address,undefined -fno-omit-frame-pointer.
Tests inspect red-to-blue frame transitions, every PTS, stream end, seek,
signature mismatch, malformed inputs, size limit and asynchronous cancellation.

### Inline audio

The GTK owner calls stream_set_muted(s, FALSE) only for direct user actions.
Each new stream and replay starts muted. The worker uses lilt_video_read_pcm
only for an opted-in track. It accepts the normalized video PTS and emits a
block of 1,000 signed 16-bit little-endian mono samples at 24 kHz. The decoder
has its own restricted stdin-only byte snapshot. It trims on sample boundaries
when a seek, mute or discontinuity interrupts the sequence.

The GTK thread alone owns the optional SDL2 output device. It submits each PCM
block together with the displayed frame. Backpressure holds the queue below
three blocks. A missing track, failed output or stalled queue falls back to
muted video. Seek clears the queue, pause suspends output, and mute, EOF or
close release it. This is frame-paced playback, not hardware-clock lip-sync.
No Web Audio, capture, arbitrary URL, page autoplay or remote streaming follows
from this feature.

Run media/tests/stream-audio.sh from the project root. It uses an isolated
directory under tmp/, synthetic MP4 and mandatory SDL dummy output. The test
checks matching frame colors and tone/silence markers, pause, seeks, EOF,
unavailable-track fallback and close while work is pending. No desktop or
physical sound device is required.
