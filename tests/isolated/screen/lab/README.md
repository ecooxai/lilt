# Lilt private browser lab

**Linux x86-64, controlled fixtures only.** This is a small, relocatable
developer build, not a public site mode or a shipped browser upgrade. No
new permissions apply to Lilt's ordinary page loaders. The implementation
is C11 using the project's renderer, DOM, QuickJS and media bridges. Python
is a build/test tool only: neither the staged package, the private servers,
the C session controller nor the optional click demonstration requires
Python to run.

### What runs

1. The host accepts one finite profile. It refuses arbitrary URLs, ports,
   files and capture settings. It requires a separate, owner-only Xvfb
   display with TCP and MIT-SHM disabled. The normal desktop, a saved
   browser profile, keyring and real devices are not used.
2. A test-only C origin process makes a short-lived CA and one loopback
   leaf in memory. It binds two ephemeral IPv4 loopback ports; one serves
   the selected document and scripts, the other serves a fixed JSON reply
   or media parts. Requests must follow the declared order, method, host
   and Origin. Cookies, credentials, ranges, body framing and redirects
   are not part of the profile. Only the public root certificate is
   written to a freshly allocated private directory, then removed.
3. A separate C broker trusts only that root for this job. The **host**
   derives every grant from the active fixed profile. An incoming script
   cannot choose a destination, steer a redirect, extend a lease, supply a
   path or provision a credential. The broker requires its own checks of
   URL, TLS, CSP, MIME, CORS, body and entity hashes. The guest and host
   independently check the in-memory inputs and response ordering.
4. The isolated guest receives no bytes until readiness, digest,
   namespaces, files, empty environment, seccomp, descriptor identity,
   capability and resource checks succeed. The GTK viewer gets only its
   own private X socket and native 800×600 RGB24 surfaces. No user
   desktop, clipboard, file picker, capture or audio device is connected.
5. The **C controller** owns all pipes, authorization, input, foreground
   rendering receipts, cancellation, deadlines, rekey and process
   teardown. The supervisor compares each decoded RGB region to its
   corresponding document paint and verifies the DOM progress indicator.
   The GTK side re-reads its actual window before acknowledging each
   frame. An optional test observer checks independently captured X
   images against those hashes. No page string or pixel bytes are sent
   to the console.
6. One native click is accepted after the first readback of each document. Only a valid
   frame receipt plus a native media click can release GETs 5–6 of the
   incremental film. A separately armed F5/Escape phase acknowledges
   the race between GET 5 and the next event. Its lifecycle keys never
   reach page scripts. A held response is released only **after** the
   broker, guest and decoder exit. Reload blanks the same window, replaces
   the session identity and starts fresh private authorities.
7. Helpers and any reparented namespace init are accounted for by PID
   and expected exit status. An extra child or a failed cleanup is a
   failure. This is an intentionally finite, serial experiment. Current
   bounds include one media job at a time, one optional reload, ten
   paints per document and 11 seconds aggregate host deadline. A normal
   credentialed app, ongoing streaming, real-time A/V sync and a browser
   for arbitrary untrusted sites require substantially more work.

### Rebuild on the lab image

Start at the project root with the pinned local decoder, GTK3, GLib,
libsoup 3, FFmpeg, OpenSSL 3, bubblewrap, Xvfb, xauth and xdotool.
The ordinary local build also supplies pinned QuickJS. Generate the
two **project-owned synthetic** MP4s as described under Ordered and
Stream in [the previous integration](../README.md). No downloaded site
asset is used. A digest mismatch must be reviewed, not auto-accepted.

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
watch_run() { name=$1; shift; /usr/bin/python3 tests/monitor.py "$name" "$@" && grep -Fq '"flags": []' "tmp/$name.json"; }
watch_run lab-build make -s -j1 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/paint.mk -f tests/isolated/screen/screen.mk -f tests/isolated/screen/lab/lab.mk lilt-lab
watch_run lab-check /usr/bin/python3 -B -O tests/isolated/screen/lab/verify.py
watch_run lab-relocate /usr/bin/python3 -B -O tests/isolated/screen/lab/relocate.py
```

Use a unique monitor label each time; stop on any nonzero exit or flag.
Once built the complete package is the directory
`build/isolated/capsule/`, mode 0700. Keep all files together. System
shared libraries and display tools must match; the package is *not*
a cross-distro standalone distribution. Build-time SHA-256 identity
checks bind the helper images to this build, not a release signature.

### Run the package

```sh
watch_run demo-private build/isolated/capsule/demo.sh stream
```

This helper only supplies a fresh private Xvfb and pointer/key stimulus;
it does not parse media, issue requests or acknowledge protocol frames.
The display disappears after the test. These are not launch instructions
for the normal UI on :100. No additional server setup or credentials.

* `search`: enter the only approved term in an HTML search field. The
  demo sends a typo, Backspace, correction and Return via XTest. A normal
  Lilt same-origin form GET, a hit-tested link and Play visit three
  documents in the **same** GTK window using the same ephemeral TLS
  listeners. See below.
* `lesson`, `gold`: different JSON-driven palettes with the same HTML.
* `movie`: six approved GETs seal the silent clip before Play.
* `stream`: first video paint before requesting the final two parts.
  Four 480×270 samples at 0, 250, 500 and 750 ms, then an ended event.
  PCM is decoded to muted counts only.
* `deny`: omit ACAO on part five; require the blocked indicator.
* `escape`, `reload`: hold the fifth reply until the C host tears down
  playback. The latter requires blanking and a successful new generation.

The independently launched verifier is deliberately powerless over
resource selection, media bytes, session keys, network and route order.
It provides native pointer/keyboard gestures, checks process and window
identity and captures just the test window. No live site result is claimed.

### Controlled search to playback

```sh
watch_run demo-search build/isolated/capsule/demo.sh search
```

This is one authored project-only flow, not a query to a real search
engine. A private in-memory server serves `/catalog`, `/results?q=light`
and `/film`, plus two independent classic scripts on each of the first
two pages and one script on the last. The parser sees a deferred view
before its synchronous dependency. Both must pass policy and integrity,
resolve their own currentScript, execute in dependency order and update
the visible seal. No dictionary of site-specific browser APIs is injected.

The private viewer accepts lowercase ASCII, Backspace and Return only
after a hit-tested tap in the search field and explicit per-edit prompts.
The real form serializer derives the target from the control. The link
target comes from layout hit testing. The guest passes only a numbered
transition; the session owner independently checks its fixed route graph
and accepted term. A fresh credential-free transport and a disconnected
guest are created for each document. The previous worker is reaped and
its surface blanked before the next generation reaches the same GTK
viewer. This adds no keyboard channel to the public diagnostic or site scripts.

The renderer's **private** `LILT_GRID_TEXT` build uses an original 5×7
ASCII cell set, single-line blocks and the lab caret. It can draw this
limited layout without granting the renderer access to host fonts,
display or files. The desktop browser still uses Pango and its native GTK
editor. This is neither general text shaping nor a public scripting mode.
