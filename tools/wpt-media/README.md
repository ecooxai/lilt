# Offline media API checks

No media bytes are loaded. This sample measures API behavior only: not
codec support in actual playback, streaming, live sites, or the full WPT
suite. Neither browser uses a visible display. No device is requested.

From the repository root (worker must sit next to its matching CLI):

    env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-media/run.py --jobs 4 --binary build/lilt

Python 3, Node, Chrome, curl and tests/monitor.py are required. Source files
are fetched from a fixed WPT revision on first use and verified by SHA-256
under .work/. Cached runs need no further downloads.

## Pinned source cases (64)

The [MSE sources](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/media-source)
contribute 57 isTypeSupported checks (33 negative, 24 positive), two URL
creation cases and the first synchronous closed-state case. The
[media elements sources](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/html/semantics/embedded-content/media-elements)
contribute four initial state checks. Source file hashes, registration
counts and one-based inclusive source line spans are in manifest.json;
empty spans select the whole inline script. Test bodies are unchanged.
Local HTML wrappers provide the required audio and video elements.
Tests needing media manifests, playback, an auxiliary source loader,
hardware, timers or network access are excluded.

## Separate project checks (48)

empty-ranges.js is **not WPT**. Eight tests per combination cover audio
and video buffered, seekable and played ranges: empty length, interface,
brand, independent snapshots, index exceptions and missing arguments.
These do not test non-empty intervals or attached SourceBuffers.

## Interpretation

Chrome runs upstream testharness.js and the local reporting adapter;
outcomes, counts and an ordered test-name digest must agree. Lilt runs
the same local adapter with --enable-local-scripts --dump. The adapter
uses upstream assertion functions with local registration, completion
and reporting, not wptrunner. There are 13 reporting controls outside
the denominator. Neither media nor DOM APIs are polyfilled.

P = normal return, F = failed assertion, T/R/E = type/reference/other
error, U = incomplete or mismatched registration. Numbers count observed
assertions. A strict pass requires a passing Chrome result, an identical
positive count, and applicable guard checks. Seven project guards verify
positive object URL creation, a supported codec, both state values and
constants as numeric zero on both media elements, and a numeric NaN for
closed MediaSource.duration. This avoids crediting equal missing values,
isNaN(undefined), and helpers returning the same result for every input.
Guard failures demote otherwise passing affected cases to inconclusive.

The monitor records CPU, sampled PSS, max RSS, disk free, writes and
shared artifact growth per run. Subsecond runs may have only one sample.
These are functional checks, not comparable performance timings.

## Results

Chrome 156.0.8078.47 passed 64/64 and separately 48/48 in both runs.

* 570331cf + b82a614d: 50/64 raw, 47/64 confirmed; 14 failed,
  3 inconclusive. Project 12/48 passed, 6 failed, 30 unsupported.
* 3cd5d25c + 6ac545b8: same pinned results. Project 16/48 passed,
  8 failed, 24 unsupported. The four gains are the TimeRanges interface
  and brand for video buffered and seekable. All 16 in those groups now
  pass. Audio and played ranges remain absent in this snapshot.

Both snapshots missed one bare video/webm rejection, three valid WebM
checks, eight valid MP4 checks and both video initial states. The closed
duration and two audio initial states were inconclusive. Codec matches
must not be counted as decoder coverage; keep support declarations tied
to actual supported formats.

### Stateful media candidate 65dc82c1

Against the same manifest, 57/64 strict offline media checks passed (Chrome
64/64). The three former vacuous matches now assert actual numeric initial
states. All 48 **separate custom** empty TimeRanges checks passed, including
video.played and audio.buffered/played/seekable. Empty audio state is not
evidence of standalone HTML audio playback. Seven remaining MIME mismatches
are not advertised simply because another browser supports them. Decoder
evidence for actual fixture codecs is under media/codec_probe/.
