# Lilt

A small C11 browser and independent web engine. Lilt parses markup, builds its
own document tree, applies CSS, computes layout, paints pages and handles
navigation. It does **not** embed Chromium, Blink, Gecko, Firefox or WebKit.
Chrome appears only in separate test tooling.

**Status: experimental, not suitable for private browsing, logins or sensitive
data.** This is not daily-browser parity. YouTube's server responds to a page
request, but Lilt does not yet run its complete web application or play its
streams. The [isolated Linux test](tests/isolated/README.md) has executed
inline and static, same-origin HTTPS scripts in disposable, disconnected
realms. Neither a search result list nor a working player was verified.
The normal application does not run JavaScript from public websites.

## Run on Linux

Use a C11 compiler and pkg-config with GTK 3, GLib 2.66+, libsoup 3, epoxy,
Pango, Cairo, libpng and libjpeg. On Ubuntu the main development packages
are libgtk-3-dev, libsoup-3.0-dev, libepoxy-dev, libpng-dev and libjpeg-dev. The GPU backend needs desktop OpenGL 3.2.
Keep the Linux binaries together. Network HTML/XHTML tokenization and
structure recovery run in the sibling `lilt-markup`; image bodies go to
`lilt-raster` (PNG via libpng; JPEG via libjpeg, including libjpeg-turbo).
The host owns the origin and response policy, validates monotonic source
spans and prior parent links, and constructs DOM objects and styles. The
parser does not receive URLs, paths, cookies or device privileges. Raster
output is limited to checked RGBA rectangles up to 4 MP apiece and 5 MP
per document. No in-process fallback for missing helpers. Internal pages
and trusted local files use the same parser routines directly. Temporary
resource limits, Linux-only confinement and a limited HTML/CSS grammar are
not a guarantee of safe public scripting. See licenses of the installed
system libpng and libjpeg distributions; no library sources are vendored.

Local video requires an FFmpeg executable. On the project’s verified Linux
x86-64 build, HTML video bytes go through a separate restricted C decoder
linked against matching FFmpeg shared libraries. The offline build probe is
strict: without the matching checked headers and libraries it retains the
legacy local-only process path. See [decoder setup and licensing](media/decoder/README.md).
Tests can use Xvfb.

    cd ~/project/lilt
    make -j5 browser
    DISPLAY=:100 ./build/lilt
    ./build/lilt --cpu https://example.org/
    ./build/lilt --dump --width 800 --height 600 --screenshot page.png about:home

The full build defaults to **V8**. Choose **Settings → JavaScript engine**
to switch to the original **QuickJS** backend; save and reload. The option
changes the VM, not what scripts are allowed to do. See [engine setup and
verification](docs/javascript-engines.md) for direct archive pins, the
third-party Temporal build dependency, a local test and the lightweight
`make all scripts` variant. Lilt and its engine bridge stay in C11.

Use your own DISPLAY if :100 is not available. The UI auto-selects GPU
composition when a supported hardware context is available, otherwise Cairo.
Use --cpu to skip GL or --gpu to request GL even with a software driver. The
status bar shows the active backend. Layout, text shaping, rasterization and GTK
controls remain CPU-side. This is **not** a GPU-accelerated rendering pipeline
throughout. Offscreen screenshots use the same page engine with a CPU surface.

[The separate WebGPU experiment](tests/webgpu/README.md) exercises a fixed
local page with an actual navigator.gpu call, adapter/device promises, bounded
commands and Lilt canvas readback through [wgpu-native](gpu/README.md).
Tesla T4 and software Mesa Vulkan pass the same triangle, clear and validation
checks; a missing adapter returns null and leaves the CPU-drawn page intact.
This test-only feature supports one exact shader and one submission, not
general WebGPU. Normal CPU browsing works with no GPU devices, no dedicated
software Vulkan adapter and no GL display extension (tests/cpu_only.sh).

The dedicated preview, **not normal startup**, opens the three requested
sites in order using --preview-sites: YouTube, ChatGPT and Google. Their
static responses are not working web applications. On WTDLA, after a
verified build, manage that single preview with:

    /usr/bin/python3 tools/preview.py start
    /usr/bin/python3 tools/preview.py status
    /usr/bin/python3 tools/preview.py restart

The helper requires X11 on :100, xwininfo, xprop, xdpyinfo and libX11.
It marks one process under private ignored tmp/preview/, checks its PID,
start time, executable, launch token and mapped X11 owner, and only asks a
matching previous build to close gracefully. It neither installs autostart
nor manages an unrelated browser. A restart uses a new executable hash.
Preview startup never enables page scripts.

- The **⋮ More** menu groups New tab, Home, Open file, Find, recording,
  Console and Settings. Its compact layout preserves the address field at
  320 and 375 logical-pixel desktop window widths. The version is beside Lilt
  in Settings. A running tab recording or active virtual input keeps its
  stop control visible outside the menu.
- Ctrl+L focuses the address bar. Ctrl+O opens a document or trusted local
  MP4/WebM file. Ctrl+T opens a tab; middle-click opens a link in a new tab.
- Ctrl+Tab switches tabs; Ctrl+W closes the current one. Alt+Left/Right goes
  back/forward, Alt+Home opens Start. Ctrl+R or F5 reloads; Esc stops loading.
- Ctrl++/−/0 adjusts or resets zoom. Page Up/Down and scrolling move the page.
- Ctrl+F finds rendered text. Use Enter or F3 to move forward, Shift+Enter or
  Shift+F3 to go back, Escape to close. Find stores up to 500 hits.
- Ctrl+Shift+J toggles the page log. The current local script sandbox keeps
  eight short text lines (up to 223 UTF-8 bytes apiece) in memory. No object
  inspection, evaluation prompt, stack traces or console text sent to stdout.
  Navigation replaces the log. Treat page-provided messages as untrusted.
- Ctrl+K adds an explicit `? ` search prompt. Submitting the query sends it
  to Google. Ordinary non-URLs are not silently forwarded. Same-origin HTTP
  Refresh and HTML meta refresh are limited to four hops; Escape cancels.
- **Settings → User-Agent** edits the browser's compatibility string. Save and
  reload to apply it. Reset to Chrome default, then Save, removes the override.
  The Linux default matches the installed Chrome 156 test browser's measured
  navigator.userAgent and outgoing request event; the Mac and Android profile strings are unverified.
  This changes a compatibility string, not engine features. Lilt does not add
  Chromium client hints. Each navigation snapshots a single value, including
  redirects, same-origin resources and the optional local script worker.
  Overrides are 1–512 printable ASCII bytes without outer spaces; control
  characters are rejected. They persist in a private user configuration file,
  normally ~/.config/lilt/user-agent, not the project. Never enter secrets.
- **Settings → Virtual camera and microphone** opens a preview studio, disabled
  by default. Solid blue/black and silence require separate page permission.
  Local clips are preview-only. MP4/WebM video and MP3/Ogg/FLAC/M4A or video soundtracks
  can now loop the first eight seconds in addition to Y4M and WAV sources.
  [Media scope](media/README.md) covers the 16 MiB compressed input limit,
  fixed local-file decoder and format-specific restrictions.
  No real camera, microphone or desktop is captured. Network pages and
  selected files are never eligible for the experimental input API.
  Local MP4/WebM plays in Lilt's own player. Audio starts muted; click
  Unmute to enable sound with an available SDL2 system library. Synthetic
  audio tests use only SDL's dummy output.
- HTML forms: the preview supports simple same-origin GET forms with text,
  search, single-select, textarea, checkboxes, radios, hidden values, Reset and
  Submit. Interactive native editors are overlaid on the rendered controls.
  POST, passwords, file uploads and cross-origin submissions are not supported.
- HTML video controls accept co-located local files or same-origin numeric
  loopback clips (16 MiB, WebM or MP4) on explicit click only. No autoplay or
  preload. Click the video to play inline (muted), then click or use Space to
  pause/resume. Click the seek track or use left/right for a five-second seek.
  With the video focused, press M or use the sound button to toggle optional
  SDL2 output. The default is muted. Background tabs pause; Shift+click
  opens a detached player. Inline frames are paced at 24 fps, double-buffered, max 1280×720 and
  five minutes. [Decoder limits](media/INLINE_VIDEO.md). Trusted fixtures only;
  this is not remote playback, adaptive streaming or a YouTube implementation.

### Record a visible page

Choose **Record**, then a **new .webm** file. The button changes to **Stop**.
Lilt paints only the active tab's engine surface to a bounded queue and a
separate FFmpeg VP9 encoder (10 fps, up to 1280×720 and five minutes).
It never opens an OS screen API or captures a desktop, camera, microphone,
browser toolbar, native overlays or player windows. A slow encoder repeats
frames rather than growing the queue. Navigation, tab switch and app close
finish the recording. No old file is replaced. Linux synthetic checks decode
the saved files and inspect viewport colors and video-only stream metadata.

## What works and what does not

The local script worker and the host must be rebuilt together. They exchange
only the active DOM records and source bytes, with document and action IDs.
The separate synthetic test target compiles a restricted copy of QuickJS
(2026-06-04, MIT; see build/deps/LICENSE.quickjs). tools/quickjs_policy.sh
verifies the extracted source digest, preserves the original file and license,
and replaces its internal string-eval entry point in a generated build file.
The ordinary local worker still uses the unchanged library. A dependency
upgrade must review this hook and rerun the trial, not just change a digest.

MSE fixtures expose immutable TimeRanges via SourceBuffer.buffered and
video.buffered, including partial segmented MP4/WebM data and intersections
of separately appended audio and video. Only complete supported units are
reported. video.seekable still describes actual decoder availability. See
media/timeline/README.md for bounds and tools/wpt-media for the separate
offline API comparison. A media type match does not prove codec playback.

HTML audio/video interface constants and fresh range snapshots are available.
The played history tracks actual forward movement, excluding explicit seeks.
There is no general standalone HTML audio player yet. SourceBuffer needs
explicit codecs; a video container may carry a standalone audio track.
See media/codec_probe/ for current decoder evidence. media/codec_progress/
is a private test build only; progressive Vorbis remains unsupported.

For faster local correctness testing, make -s LILT_TEST_JOBS=6 parallel-smoke
runs the same recipes as smoke on isolated temporary X servers. Do not use
these parallel test durations as a measure of browser performance.

A bounded CSP subset narrows style, image, media, base and form permissions;
it cannot add new origins or device access. See docs/REMOTE_JS_GATES.md for
limitations. This is not a complete containment or CSP implementation.

Use ./build/lilt --readiness https://example.org/ to inspect aggregate counts
of script declarations, inline bytes, forms and DOM fields in the initial
HTTP(S) document. No document resources, scripts, title, URLs, source text or
nonces are returned or persisted. A declaration is not runtime support.

HTTP(S) navigation uses default TLS verification. The current loader reads up
to 4 MiB per body, limits redirects and only loads bounded same-origin PNG/JPEG
and CSS resources. Local HTML subresources must stay beneath the document's
folder. Text, simple links, headings, lists, block and inline content, selected
CSS selectors, box-model declarations, borders, gradients and basic positioning
work. Tables share column widths across row groups, including simple spans.
Flex containers support row/column direction, wrapping, order, growth/shrink,
gaps, alignment and link hit testing. Full intrinsic sizing, row spans, border
conflict resolution, baseline alignment and orthogonal writing remain partial.
XHTML style and script content decode character references outside CDATA, but
there is no standalone XML parser. Unicode and accessibility remain incomplete. No full cookie/session, storage, extension or download
system is implemented.

The **Linux-only local JavaScript experiment** uses an isolated
[V8 worker](docs/javascript-engines.md) by default in the dual package.
Its alternate engine builds a standalone C QuickJS core (not its OS/std modules) from the official pinned archive checked
by SHA-256. See tools/quickjs.sh. Its MIT license is copied to
build/deps/LICENSE.quickjs. The QuickJS worker runs in its own process on Linux
x86-64 or AArch64, with a syscall filter, a 16 MiB JS heap, address-space,
execution-time and stack limits. A small validated message transfers text,
class and style changes back to Lilt. This is not a security audit or a
production sandbox. Scripts run on **explicitly enabled local files only**.
In addition to inline code, the parent can read regular .js and .mjs files
beneath the document directory without following symlinks or loading network
programs. Explicitly list each dependency with
`<link rel=modulepreload href="./data.js">` and load the entry via
`<script type=module src="./start.js"></script>`. The bounded module map
supports static and dynamic imports, cycles, re-exports, live bindings and
top-level await on locally settled jobs. It cannot fetch missing files, use
bare specifiers or honor import maps. Ordinary scripts see the complete
tree, followed by the ready async queue in document order and then ordered
deferred scripts/modules while the document is interactive. This deterministic
order is not streaming HTML parsing. Local integrity-tagged files are skipped.
Only open trusted local files with this switch. See the independent
[module diagnostics](tools/wpt-modules/README.md) (project cases, not WPT). The initial frame includes a small event system,
bounded microtasks, class lists, basic attribute reflection, selector lists,
combinators, a subset of relational selectors and an initial geometry snapshot.
Selectors support escaped names, attribute flags and a bounded subset of
:is, :not, :where, :has, :scope and :nth-child. This is **not** a live
general browser DOM: static list snapshots are arrays, attribute snapshots are not live
NamedNodeMaps, and no full form or namespace semantics are promised.
The worker exposes a subset of URL, URLSearchParams, UTF-8 TextEncoder,
TextDecoder and string FormData. The decoder supports streamed UTF-8, UTF-16LE
and BE, Big5, Windows-1252 and x-user-defined, including DataView offsets.
Big5 uses a pinned, read-only WHATWG lookup table generated once by
[tools/big5.py](tools/big5.py), not a run-time network or file lookup; see
[license](src/data/WHATWG-LICENSE). Other bounded C types include Headers,
Blob, Request, Response, AbortController, AbortSignal, text-only FormData,
and finite byte-stream readers. Default ReadableStream sources can start,
pull, queue chunks, report desired size, close, cancel or return an error.
Request and Response can clone live byte sources and consume them
asynchronously. BYOB readers are not supported. The local realm caps bodies
at 128 KiB, consumer chunks at 256 and outstanding read requests per reader
at 32. Local files use a synthetic virtual address; no system path is exposed.
The [Request tests](tools/wpt-request/README.md) check object semantics,
not access to a real server. See also the [stream](tools/wpt-stream/README.md),
[query](tools/wpt-query/README.md),
[encoding](tools/wpt-utf8/README.md) and [Response/Body](tools/wpt-body/README.md)
WPT samples. None is full WPT or a network Fetch conformance result.
There is no public-page script execution, general fetch, complete browser
event loop, WebRTC, full MSE, EME or DRM.

    make scripts
    ./build/lilt --enable-local-scripts examples/script.html
    ./build/lilt --enable-local-scripts examples/field-guide.html
    ./build/lilt --enable-local-scripts examples/reading-room.html
    ./build/lilt --enable-local-scripts examples/input-lab.html

In the Field Atlas fixture, click **Save this stop** and **Next habitat**.
The GUI preserves one isolated local-file scripting realm across deliberate
type=button clicks (also Tab + Enter/Space), simple text/search/textarea
edits, single-choice selects and checkboxes. Reading room is an offline demo:
filter by title and format, check Starred, and pin a note. No persistence.
Visible local text values are sent to the opt-in worker as UTF-8 strings up to
2,047 bytes; longer values stay in the editor. A burst of edits may coalesce
before a change event. Disabled, readonly, password and hidden typed input
are excluded. No complete form event/default-action semantics yet.
The foreground GTK loop schedules at most 32 timers/animation callbacks.
Delays are clamped to 4–60,000 ms; animation requests target 16 ms (not
hardware vsync). Timers accept functions, not string code. Up to eight due
callbacks run per turn. Background tabs and minimized windows pause host
wakeups until foregrounded, but elapsed wall time is not paused. Local pages
observe `document.hidden`, `visibilityState` and bubbling `visibilitychange`.
A switch during a script task is reconciled after that task. An active
visibility listener alone is enough to keep the scripting session open.
Request cancellation and event listeners support AbortSignal followers,
`AbortSignal.any` over bounded iterable input, and `AbortSignal.timeout`
on the same timer queue. Timeouts here use elapsed time, not a full browser
active-time model. [Selected cancellation tests](tools/wpt-abort/README.md)
report assertions separately from the single no-assertion test.
Listener state, microtasks, class/text changes, document titles and safe dynamic nodes are committed only
after validation. A worker receives no GTK resources, paths, network handles
or raw keyboard events. Only the browser's private command pipe can be read;
the snapshot output is size-bounded and IDs are matched to that tab's tree.
Navigation drops the session. A timed-out handler leaves the last good frame
visible. Each session has a 16 MiB JS heap, one CPU-second, a 15-minute wall
deadline and at most 192 input/timer updates. Entering another page starts over. This is
not an unrestricted JS event loop; there are no remote scripts, network APIs,
real device permissions or automatic form submissions. Screenshot mode is still
one-shot. The Linux-only helper cannot be enabled via a web page.
See the [remote execution validation gates](docs/REMOTE_JS_GATES.md) for why
network pages are kept outside this preview.

### Virtual input demo

On the trusted local Input lab above:

1. In Settings, open **Virtual camera and microphone…**, enable the switch,
   choose Pure blue or Dark plus Silence, and click Done.
2. Click **Allow virtual input for this page…**. Choose one or both sources.
   Nothing is preselected. Click **Allow for this page**, then close Settings.
3. Click **Test both**, **Video only** or **Audio only**. The page verifies
   an actual RGBA sample and/or a signed 16-bit audio block. **Stop tracks**
   ends the stream but retains permission. The toolbar's **Stop** button
   revokes permission. Changing sources, turning the studio off and reloading
   or navigating also revoke it. No permission persists across loads.

This is a bounded **subset**, not WebRTC or physical capture. The opt-in worker
accepts boolean getUserMedia constraints, lists only allowed sources and exposes
basic tracks, srcObject/play/pause and a pull-only track processor. Frames are
solid 320×180 RGBA; audio is mono 48 kHz silence in 480-sample blocks. No
real-time pacing or full Streams/WebCodecs support. Per document: 12 stream
creations, 24 processors, 64 sample pulls. Neither studio files nor real devices
enter the interpreter. The worker only receives a verified permission bitmask.
An in-flight script is discarded on mid-update revocation. A new local page
requires new consent.

GTK, GLib, Cairo, Pango, libsoup and libepoxy are external system libraries,
not bundled browser engines. GTK, GLib, Pango and libsoup are LGPL libraries;
Cairo is MPL/LGPL and libepoxy MIT. FFmpeg is a separate executable; its
licensing depends on the installed build and codecs. Check package licenses
before distribution. SDL2 (zlib license) is dynamically loaded for optional sound. This project's production source is C only; the Python,
Node and shell files are external testing, fixture and build tools.

### Local segmented video experiment

In an explicitly enabled local page on an isolated-decoder Linux build, a
script can attach one MediaSource to an existing video via an object URL.
One combined SourceBuffer, or separate video and audio SourceBuffers, accept
up to 64 nonempty pieces and 4 MiB total per document. The supported pairs
are fragmented MP4 with H.264 and AAC, or WebM with VP9 and Opus. Calls
copy their input; update and abort events run as queued jobs. In the
Linux isolated build, a user gesture can start **muted** playback with
only the initial bytes of a combined clip or both tracks. The host validates
each append and queues it to a restricted decoder. [Split playback](media/splitprogress/README.md)
uses independent queues and clocks real decoded PCM to memory, not speakers.
When either active track runs out, the presentation clock holds until more
data arrives. The [replay controller](media/replay/README.md) retains the
bounded prefix: setting `currentTime` ahead of the decoded extent keeps the
old frame visible until data arrives, and rewinding during pause preserves
the pause. `buffered` and `seekable` expose snapshots of one continuous
range. Rewinding re-decodes the retained prefix, not a random network range.
At endOfStream the final seal must match every prior prefix.
For already complete clips the [packet worker](media/dual/README.md) can
also join separate tracks without transcoding. Play promises resolve on decoded playback, not on
enqueue. Synthetic UI checks observe metadata, the media clock, pause,
resume, end, replay, seek, volume changes and navigation cleanup.

Initial audio/video offsets of up to five seconds have been tested in the
isolated decoder, including seeks, synthetic silence and delayed first frames.
This is bounded, in-memory playback. No autoplay, adaptive
bitrate switching, DRM, discontinuous ranges or pre-seal speaker output. The clocks
are partial HTMLMediaElement semantics. See [parser scope](media/mse/README.md).

To try the normal binary with the two **local**, generated MP4/WebM
examples: run the command below at the repository root and open one of the
two commands listed in `tmp/generate-demo.out`. Click Play, wait for the first segment to run out,
then request more pieces. The second color appears before the fourth
piece is made available to the decoder. Nothing needs to go online.

    /usr/bin/python3 tests/monitor.py generate-demo /usr/bin/python3 tests/local_prefix.py --write-demo

Reproduce the two-color synthetic playback checks after `make test-build`:

    SDL_AUDIODRIVER=dummy /usr/bin/python3 tests/monitor.py segment-demo \
        xvfb-run -a -n 110 /usr/bin/python3 tests/mse.py --gui

### Network and website milestones

The [network roadmap](docs/REMOTE_JS_GATES.md) prioritizes shared browser
capabilities for YouTube, ChatGPT, Google, TikTok and X, in that order.
These are **pending interactions**, not claims of support. The normal app
does not run remote JavaScript. Its [URL comparison](tools/wpt-origin/README.md)
covers selected normalized origin and serialized HTTP(S) URL values; this
is distinct from website compatibility. Private test-only builds can run
scripts, declared module graphs and bounded fetch trials against two synthetic
loopback origins. This includes credential-free cross-origin GET with
explicit per-hop origin checks, restrictive CSP intersection and invalid
grant rejection. The private test target also supports bounded anonymous
XMLHttpRequest GETs using the same host transport, with response metadata,
ready-state transitions, abort and reuse. No preflight, credential forwarding
or general XHR support is implied. These private requests are not available
inside the separate anonymous site observer. An additional private GTK test checks the complete path
from two generated HTTPS pages through signed scripts, same-origin GETs,
separate track assembly, replay, frame colors and a dummy audio sink.
The MP4 page loads its pieces immediately; the WebM page requests them
after a button click. These two buffer fully before playback. Separate
`tests/trial_prefix.py` fixtures exercise pre-EOF playback, starvation and
recovery. `tests/local_prefix.py` repeats the color and time checks using
real clicks on the ordinary desktop binary. Both support `--split` for
independent SourceBuffers, including `--write-demo --split`. Add `--seek`
to check an unbuffered jump to 1250 ms, a paused rewind to 250 ms, and the
first decoded frame after replay. Two additional
pages verify that switching tabs preserves the correct identity and that a
late reply cannot update a replacement document. This does not show public
streaming. The worker never controls network sockets, and these fixtures
install neither a system certificate nor a public listener.

    /usr/bin/python3 tests/monitor.py private-video \
      xvfb-run -a -n 110 /usr/bin/python3 tests/trial_gtk.py

The isolated HD test is a separate private HTTPS experiment. It exercises
a signed script → JSON metadata → second signed script → range-requested
WebM, ending in the mapped GTK surface of the test app. It does not fetch
or play a public site. The test only opens synthetic loopback data inside
an isolated X server, with a dummy timed audio sink, no speaker.

    /usr/bin/python3 tests/monitor.py private-hd \
      xvfb-run -a -n 110 -s "-screen 0 1280x900x24 +extension GLX" \
      /usr/bin/python3 tests/trial_hd.py

The player pins the declared final URL, media type, length and strong ETag
from its controller manifest before appending any piece. Run with --changed
to have the server advertise a different representation at the sixth request;
that response must not enter the existing buffer. The harness separately checks
a SHA-256 digest of delivered bytes. An ETag alone is not authentication.

This proof supports finite, same-origin, explicit first/last byte intervals
for raw media or binary data only. The broker checks exact status and
Content-Range, body length, retained byte budget and deadline. An ignored
Range request is deliberately unavailable to the partial-media path.
Only numeric offsets can cross the worker boundary. Each document gets
up to 32 requests of 128 KiB and 4 MiB total, separately from ordinary
GETs. A single transfer buffer is reused; each Response owns its copied
payload. These are not support claims for HTTP multipart ranges, a general
streaming downloader, adaptive bitrate selection, or unrestricted JS.

[Paired evidence](evidence/standards/README.md) lists both/Chrome-only/
Lilt-only/neither results by case rather than pooling unrelated samples.

## Verification

The [paired report](evidence/standards/dom67r.json) records a monitored Linux
gate. Read each selected cohort independently, including overlapping raw,
strict, inconclusive and timeout outcomes. A separate [traversal comparison](tools/wpt-walk/README.md)
covers 61 selected TreeWalker / NodeIterator checks. The constructor,
navigation timing and scripted WebGPU checks are custom, not WPT.

    mkdir -p tmp
    export NO_AT_BRIDGE=1
    make -j30 all scripts build/check build/gui-test build/gl-test build/ua-test
    xvfb-run -a -n 110 make check gui-check gl-check ua-check
    sh tests/script.sh
    sh media/tests/run.sh
    xvfb-run -a -n 110 sh media/tests/clips.sh
    sh media/tests/player.sh
    sh media/tests/player-audio.sh
    SDL_AUDIODRIVER=dummy sh media/tests/stream-audio.sh
    /usr/bin/python3 tests/dom_script.py
    make build/live-test && xvfb-run -a -n 110 ./build/live-test
    /usr/bin/python3 tools/wpt-dom/run.py --jobs 8
    xvfb-run -a -n 110 make controls-check record-check
    LILT_JOBS=30 /usr/bin/python3 tools/wpt/run.py lilt --file
    LILT_TEST_SUITE=blink LILT_JOBS=30 /usr/bin/python3 tools/wpt/run.py lilt --file

For a monitored build and local regression pass, install Python psutil for
the **test runner only**, then run these commands from the project root:

    /usr/bin/python3 tests/monitor.py build make -s -j30 test-build
    /usr/bin/python3 tests/monitor.py smoke xvfb-run -a -n 110 make -s smoke

Use the same monitor wrapper for each independent test: put the command and
arguments after a short run name. tmp/<name>.json records baseline and final
disk/RAM, project artifact deltas, child block writes and CPU at exit, and
approximate one-second tree CPU, RSS, PSS, disk writes and host headroom.
A shared host can change free space independently. Short-lived processes and
peaks can be missed; use the exit counters, not a single tree sample, for those.
If flags are present, read the log before repeating. Sustained contention lowers
the private job's priority; low disk/RAM and excessive per-job growth stop it. The [static
microbenchmark](tools/perf/README.md) covers a single geometry-only PNG;
do not interpret fresh CLI times as browser speed.

Choose a smaller worker count on smaller machines. These are **correctness**
runs, not speed benchmarks. The optional reference probe uses Node 20+ and an
isolated test Chrome profile: node tests/reference_ua.mjs. Lilt's UA tests
use a synthetic loopback server and temporary profile. The [reftest
guide](tools/wpt/README.md) explains pinned revisions, repeat commands, the
same-engine comparison rule and why a matching pair is not Chrome parity.
Chronological Git milestones, original safe engineering stills and criteria
for real-site interactions are in [evidence/index.md](evidence/index.md).
Update after reviewed milestones with `/usr/bin/python3 tools/timeline.py`.
Run the CSS/DOM dynamic subset from tools/dynamic with
`/usr/bin/python3 run.py lilt --jobs 12`. Raw test/ref equality and a
script-dependent visual difference are separate checks. The [wider sample](tools/wpt-wide/README.md)
adds 129 distinct CSS reftests and a matching Chrome baseline. From that
folder, use `LILT_JOBS=30 /usr/bin/python3 run.py lilt --binary ../../build/lilt`.
The [separate Flexbox sample](tools/wpt-flex/README.md) contains 100 additional
static pairs. Blank matches and visually incorrect pairs are reported separately.
The [synchronous DOM sample](tools/wpt-dom/README.md) checks a separate
123 subtests in 31 pinned upstream files, using a reporting adapter with
unchanged upstream assertion predicates and Chrome testharness cross-checks.
The custom runners do not implement all of wptrunner, and a same-engine
comparison may match even if both pages are wrong.
See [current handoff](agent/continue.md) for platform and measurement gaps.

macOS is the first requested native port; the Mac was offline. Linux/X11 is
the only verified runtime. Android has not been built or tested. A native
Mac build must replace the Linux-only optional script sandbox with a reviewed
platform equivalent, and Android still needs a native presentation/input port.
