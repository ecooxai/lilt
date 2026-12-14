# In-page frame decoder

The backend in inline_video.c accepts GBytes only. It never accepts paths, URLs
or commands. The **caller** must authorize the source and user gesture before
decoding. Use only trusted local or loopback fixtures. It is not a sandbox
or general remote-media capability.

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

Only the FFmpeg runtime was available on the Linux target. This implementation
uses installed ffprobe and ffmpeg subprocesses with fixed arguments, not
direct libavcodec linking. It feeds an anonymous memory descriptor on Linux,
or an unlinked temporary file, through a restricted pipe-only protocol. No
shell or input file path, user-controlled flags, network demuxer, playlist
or external MOV tracks. Requires fast-start MP4 or pipe-readable WebM.
It provides **video frames only**. The separate pop-out player owns audio.

- Input ≤16 MiB. Max 2,073,600 source pixels (2048 per axis). Output ≤1280 × 720.
- 7,200 frames (five minutes). Eight-second deadline per probe or frame read.
- One child at a time, 32 MiB single-allocation limit; Linux child address
  space capped at 768 MiB. Output backpressure is bounded by an OS pipe.
  Early close terminates the child. This is not a hostile-media security boundary.

Run media/tests/inline-video.sh to build and generate two synthetic clips.
For sanitizer checks, pass -fsanitize=address,undefined -fno-omit-frame-pointer.
Tests inspect red-to-blue frame transitions, every PTS, stream end, seek,
signature mismatch, malformed inputs, size limit and asynchronous cancellation.
