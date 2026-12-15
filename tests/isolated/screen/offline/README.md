# Disconnected response-bundle presenter

This **test-only Linux/x86-64** target connects the existing v5 document
and script consumer to two disposable processes. It does not change the
desktop browser, obtain a page, sign in, or enable an online site. There
is no URL, display, file or site selector in the command-line interface.

* The C supervisor reads one bounded pipe, ending at EOF. It verifies the
  numeric v5 lengths, status, zero hops, reserved origin, MIME and exact
  length, then binds the immutable bytes with SHA-256. This verifies
  transport continuity, **not authenticity or approval of a website**.
* Only the disconnected renderer receives the bytes. Before transfer, the
  parent separately checks identity and confinement, including both pipes,
  an empty environment, the private namespace set, no device mounts, zero
  effective capabilities, seccomp and process limits. It runs behind the
  same clean launcher as the existing isolated trials. The renderer has
  no X socket and no network or file authority. It recomputes the digest.
* The document, CSS engine, script-policy logic, QuickJS interpreter, DOM
  result checks, geometry and Cairo surface construction all run there.
  No test selects an allowed shape, color, result hash, script digest or
  position in this code. V5 still limits documents to 2 MiB, the combined
  transcript to 12 MiB and separately supplied classic scripts to seven
  (8 MiB each). The page URL must be `https://lilt.invalid/manual`.
  Only the existing strict nonce-based script subset and same-origin
  classic paths are supported. Missing, extra or refused scripts block
  before presentation. The existing CLI refuses a single
  unhandled script exception. With multiple scripts, a subsequent successful
  source still gets its turn and the numeric error count accompanies the
  commit. Neither case counts as a script pass.
* A successful guest produces one static surface, or one pre-dispatch and
  one post-commit surface. Exactly 800 × 600 RGB24, 1,440,000 bytes each.
  Record kinds, dimensions, counters, sequence, generation and document
  binding are checked. The supervisor needs EOF **and a clean guest exit**
  before opening a separate GTK viewer with fresh identifiers.
  Both namespace-init exit orders are legal. An init or inner process
  reparented to the supervisor must be waited and return the expected
  status. Otherwise the exact PID must be gone. The original single
  shutdown deadline applies. The harness rechecks all recorded PIDs
  independently, including before presentation. The viewer
  rereads the native pixels before acknowledging the frame. It has no
  script or document parser and no user profile. A private Xvfb with its
  own authority, no TCP or MIT-SHM and no normal desktop is mandatory.
* This is a finite first-paint gate, not an interactive player. The deliberate
  per-frame dwell is for observing the actual window; these timings are not
  browsing-speed results. No media loading, external stylesheet or image
  loader, user input, arbitrary network request, local file or credentials.
  The guest uses one fixed embedded font, not desktop font discovery.
  Unsupported scripts, overflow, missing glyph coverage, failed rendering
  and abnormal exits are not passes.
  The two-frame path is intentionally separate from the small, manifest-
  pinned interactive C lab.

### Ordered state and text

An explicitly typed inline JSON or JSON-LD data block is **not code**.
The consumer preserves raw text, including ampersands and malformed JSON,
for the page's own parser. Data slots share the 96-item parser order but
have no source URL, nonce-based execution path, fetch or execution turn.
Their immutable payload is capped at 256 KiB per block and 512 KiB total.
The larger-than-2-KiB sidecar supports script.text and textContent plus
ordinary replacement, not a full mutable child-node representation.
Unrecognized script types or data tags with src/nomodule still reject
the input. The controlled page uses two permitted external scripts to
read three data blocks in parser order; one contains code-shaped text
and another is over 40 KiB.

The isolated presenter links a pinned DejaVu Sans face from the system
package at build time; its licensing notices ship in LICENSE-DejaVu.
The viewer receives **only pixels and bounded frame control fields**,
not a font or a markup tree. FreeType memory faces, HarfBuzz shaping,
FriBidi order and Pango character boundary analysis live inside the
original no-filesystem worker. Intrinsic flex widths and painted text
use the same face. The old grid renderer remains separate in the
hash-pinned interactive lab.
Bounds are 8,192 code points per text flow, 65,536 per frame, 4,096
lines per frame, 1,024 runs per shape, 96px maximum rounded font size.
Only covered characters are accepted: no platform fallback, CJK font,
web fonts or broad typographic/style parity. Line wrapping, joining,
combining accents and bidirectional glyphs here do not imply complete
Unicode layout, editable caret support or bidirectional hit testing.
Controls use the same raster face.

No real-origin or network promotion is implied. Besides the explicit
reserved-origin handoff, unsupported policy/asset/markup combinations,
form and script behaviors, finite text/DOM/heap/time limits and absent
remote style/image resources can independently prevent a usable first
paint. Two acknowledged snapshots do not make an event loop, a player
or a search result. The existing private interactive transport is a
different experimental path, not a capability of this viewer.

### Reproduce with generated, local-only inputs

From the project root, after the normal QuickJS build dependencies plus
Linux x86-64 binutils, Debian fonts-dejavu-core with the pinned data and
copyright files, Cairo FT, FreeType, HarfBuzz and FriBidi headers:

```sh
/usr/bin/python3 tests/monitor.py present-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/paint.mk -f tests/isolated/screen/screen.mk \
  -f tests/isolated/screen/lab/lab.mk \
  -f tests/isolated/screen/offline/offline.mk lilt-present
env -u DISPLAY -u XAUTHORITY -u WAYLAND_DISPLAY \
  /usr/bin/python3 tests/monitor.py present-check \
  /usr/bin/python3 -B -O tests/isolated/screen/offline/verify.py
env -u DISPLAY -u XAUTHORITY -u WAYLAND_DISPLAY \
  /usr/bin/python3 tests/monitor.py present-reading \
  /usr/bin/python3 -B -O tests/isolated/screen/offline/readback.py
```

The test harness alone generates controlled local inputs, launches the
private Xvfb, and inspects the actual window PNGs and metadata. The staged
C executable and its three peers are in `build/isolated/presenter`. The
journal case takes the existing no-JS scanner through two approved tag
offsets and uses the ordinary v5 bundle formatter. Asset bytes come from
an in-memory map, not a network or any new loader authority. The matched
copy is presented only after its bytes equal the independent encoder.
Other cases vary color, width, height and vertical reflow. Output:
`tmp/present90/report.json` and `tmp/present91/report.json`. No real
website or desktop is involved.

### Offline admission, not a viewer

The separate `lilt-admission` target performs an internal synthetic static
layout/paint with no Web JS runtime or HTTP client. This is still confined
to `https://lilt.invalid/manual`. It emits a fixed 96-byte record, not
pixels. The host checks binary identity, confinement, counts, category
consistency, EOF and exit. Missing, disallowed and unrecognized sources
remain denied. Script eligibility is distinct from style, glyph coverage
and layout. An eligible script can still throw; there is no event delivery
or evaluation here.

Use the same monitored build above with an additional
`-f tests/isolated/screen/offline/admission.mk` and targets
`lilt-present lilt-admission`, then the same display-free test command
with `admission.py` in place of `verify.py`. The generated report in
`tmp/admission92.json` includes only synthetic input hashes and aggregates.

### Geometry-only envelope check (separate executable)

Add `-f tests/isolated/screen/offline/measure.mk` after the two makefiles
above and use the target `lilt-watch-admission`. The monitored test
`/usr/bin/python3 -B -O tests/isolated/screen/offline/measure.py`, with
`DISPLAY`, `WAYLAND_DISPLAY` and `XAUTHORITY` unset, uses only independently
authored fixtures. It will not acquire anything. The synthetic document
labels use the single fixed watch address so the control and the
diagnostic check precisely the same input rules. Search, a second
authority, assets, redirects and unrecognized envelopes are refused.

The separate C checker handles a maximum 2 MiB primary document,
including its exact URL, media type and enforced CSP. It is not a
renderer or a script runtime. No browser session, network client, image
buffer, Cairo paint routine or display channel is linked into this worker.
Before delivering bytes the supervisor checks the executable and
confinement; the worker's socket imports are confined to the inherited
pre-input refusal checks. It can parse, compute styles, shape text and
measure boxes. The only output is a validated 96-byte summary. Eligible
metadata is not a script execution result; a missing asset is not a
policy rejection. A measured layout is not a visible or complete webpage,
let alone evidence of playback. Do not replay arbitrary content, enable
asset fetching or forward this decision to a viewer.

### One-frame, no-runtime channel

This is a **different package** from the .invalid presenter above.
An input is exactly one v5 envelope labeled with the one declared watch
address. The checker does not assign or rewrite the URL. There is no
script VM or HTTP client in either binary. The program, CI fixtures and
regression command do not request a site. Supplying any real input
requires an independent one-off review: the diagnostic result of the
geometry checker is not such authorization.

Build as above, including admission.mk, and add
`-f tests/isolated/screen/offline/still.mk` with target `lilt-still`.
Under the same resource monitor, run the synthetic-only command
`/usr/bin/python3 -B -O tests/isolated/screen/offline/still.py` with
X11/Wayland display variables unset. It creates and tears down a private
Xvfb; it never shares the normal desktop.

- The supervisor and guest constrain the input to the fixed URL, status
  200, zero redirects, UTF-8 HTML, CSP and a 2 MiB envelope payload.
  No other responses can be supplied. The guest verifies byte identity
  and the same origin, document, base and policy boundaries. Recognized
  style directives still apply; over-budget CSP, styles, state declarations,
  font limits and truncation cause refusal. An external URL in a tag
  confers **no** request permission, regardless of its CSP.
- Nothing is dispatched: neither blocking, module, inline, deferred,
  event handler, state block, manifest, CSS import nor media. There is
  no active script, cookie jar, event dispatch, form submission,
  navigation, credential or video playback. The all-zero activity
  counters do not imply the markup contains no script, input or media tags.
  Text, selectors and CSS layout remain bounded approximations, not full
  Chromium semantics. The checker cannot turn itself into an active page.
- Handshake, executable identity, namespace separation and the existing
  process budgets apply. Exactly one RGB24 frame of 800 × 600 × 3 bytes
  may be committed. The parent requires zero interactive counters,
  the frame header and length, matching end record, EOF and an exited
  guest before launching the pixel-only viewer. It checks the native
  paint acknowledgement. The test reads the **window**, not the display,
  and verifies its raw RGB hash against the host's commitment to the
  transferred pixels. The result is a still, not a proof of interactions.
  A page consisting entirely of a placeholder or blank background must
  still be reported as such.
- Synthetic tests compare a script-free page to an identical page with
  40 inline tags, an inert state and eight external script tags; check
  layout coordinates, a second palette, and effective policy intersections;
  and verify fail-closed denial with no window. Reports in `tmp/still94`
  contain synthetic window proofs only. Do not feed site data, query
  parameters or source text into a log.

### Selectively unavailable script sources (synthetic only)

After building the above targets, also include `-f tests/isolated/screen/offline/partial.mk`.
Use `lilt-partial lilt-present` as targets. Run
`/usr/bin/python3 -B -O tests/isolated/screen/offline/partial.py` via the monitor.
It launches only a fresh private Xvfb. It does **not** enable a site,
a different VM or any HTTP transport.

This separate instance accepts the existing `https://lilt.invalid/manual`
label only. It still requires a complete v5 transcript, styles and current
intersection policy. It can commit a page with an unavailable trailing asset or
independently refused script node, provided at least one authorized classic
script remains. Inert data blocks retain text. Unavailable nodes receive no
source bytes and are omitted by the worker collector; this is not a complete
`document.scripts` implementation. Mismatched or extra supplied bodies,
incorrect integrity or MIME, invalid document state or policy, and transport
errors abort the document. No second fetch, substitution or coercion occurs.

The disconnected guest rechecks target and raw source authorization before
dispatch. Numeric source dispositions must conserve the total; the parent
requires exactly two complete RGB frames and clean guest teardown before
mapping the viewer. The test compares actual mapped pixels to host digests.
The independent 48-candidate demonstration uses tiny invented source bodies,
including seven ordered external records, one refused script and a separate
inert state block. It is **not** a real-site scale test. Both an early
ordinary script error and a denied source are distinguished from total
failure. The original all-or-nothing presenter is also checked.

### Bound assembly to display handoff

Add `-f tests/isolated/screen/offline/bound.mk` after `partial.mk` and build
`lilt-bound`. The synthetic check is
`/usr/bin/python3 -B -O tests/isolated/screen/offline/bound.py` via the monitor.
No external source or loading switch is part of this command. This is
a distinct test package; it cannot enable JS on a regular browser tab.

1. **Plan.** The same scanner used by the headless diagnostic returns
   offsets only. Independently reparse the original opening tags and
   record their positions, raw SHA-256 digest, approved ordinal, document
   SHA-256 (including URL, MIME and policy) and validated path. Exactly
   one predeclared test identity is allowed; no alternate pages, redirects,
   search, query additions, optional missing bodies or unselected records.
2. **Associate.** Assembly requires 1–7 matching, ordered, same-origin
   classic records. Assert ordinary HTTP 200, zero hops, immutable bytes,
   MIME, separate UTF-8 fields, size, deadline and tags. The 628-byte
   descriptor covers document identity, each tag and complete response,
   the v5 bundle and numerical grant counts. The deadline is the original
   same-host monotonic cutoff, not a new timeout per resource. The packet
   is in memory only. Its unkeyed checksums detect inconsistent assembly;
   they do **not** prove the source, authenticate TLS, or grant access.
   That remains the responsibility of a separately reviewed trusted
   acquisition step. The synthetic suite does not perform one.
3. **Verify.** The supervisor and the independently confined guest both
   check envelopes, ordered bounded spans, commitments, unused slots
   and deadline. Only the isolated parser examines markup. Every accepted
   external must map back to its actual open-tag offset, pass intersection
   policy and any declared integrity, and match its original canonical URL.
   All eligible external bodies are required, unlike the synthetic-only
   partial-source profile. A denied tag can never supply a program. The
   aggregate counter is checked against the actual eligible/denied sets.
4. **Present.** The renderer checks its deadline before dispatch. No
   contact with a resource broker or UI while evaluating, no script
   feedback, no further requests. A complete pre-dispatch and post-commit
   raster is required, with no policy, text, geometry or buffer fault.
   The parent reaps the guest before sending any pixels to a fresh viewer.
   The test captures two 800 × 600 window images on a separate private
   display. Each RGB digest has to match the host transfer. Even identical
   images must be captured twice. This does not prove layout accuracy,
   visible controls, ability to interact, or playback.

The bounded source budget is 2 MiB for the first record, 8 MiB per script
record and 12 MiB total (without v5 header or fixed descriptor). The
same-origin static script grammar, effective CSP and all worker limits
remain unchanged. The isolated QuickJS guest has no files open other than
two pipes, no capabilities or desktop connection and a separate empty
network namespace. Address space 256 MiB, CPU 2 s, wall alarm 3 s. The
controller requires clean teardown, end-of-input, exact record order and
no extra bytes before publication. Its own deadline is 11 s.

Fixed status reports only: zero means a committed pair was offered after
guest exit. Other values classify input, identity, policy, source,
preparation, runtime, return validation or pixel rejection (1–8), or
a refused DOM mutation stage (17–43). The remaining three integers are
program attempts and the first issue's ordinal and family. Script errors
do not by themselves establish that the displayed page changed (or did
not). No code text, stack traces, exception strings, header values,
credentials or URLs are returned. An invalid transport or expired
handoff may instead stop before any status. No incomplete result is a
successful presentation.

The primary synthetic checks include an authored error on program seven,
a successful update, an independent no-visual-effect script pair, and a
second observation without expected counts or colors. Record user-visible
facts separately from numeric diagnostics, and never promote this test
to real-site or media evidence.

### End-to-end offline producer check

Add `-f tests/isolated/screen/offline/fixture.mk` and build `lilt-fixture-loader lilt-bound`.
Run `/usr/bin/python3 -B -O tests/isolated/screen/offline/connector.py` under the monitor.
This separate, fixed-response C tool only reads its path pipe and writes
v2 records, with no network or file access. The harness substitutes its
executable for the ordinary loader in both acquisition functions and
rejects any launch of the real loader. It uses the actual process and
pipe reader, discovery scanner, source producer, assembly and private
viewer. One source spans multiple reads. No HTTPS trust, real site or
decoder is tested by this fixture.

The pipe reader may own a mutable bytearray. The script producer freezes
the exact accepted record as bytes before returning it to its caller.
The sealed assembler must **not** silently accept mutable records; the
test explicitly rejects mutable slices and views, edits the original
buffer after delivery and checks the approved copy is unchanged. A
previous test using immutable fixture records alone missed this boundary.

### Numeric-only verification of the sealed interpreter

`flow_sealed.py` constructs independent in-memory records using the
same fixed test-origin label. It has no live option or arbitrary input,
and no socket, browser or display driver. A version-5 transcript is
insufficient: each test must also include the unexpired complete grant
map, original policy bytes, exact ordered response records and hashes.
The independent checker inside the disconnected guest verifies the
table again. The guest uses the same inert JSON-aware realm ABI,
selection, policy, parse, private embedded text, layout, and commit
checks as the paired viewer. A failed check yields a canonical rejection
or a process refusal, never partial telemetry. The two internal raster
buffers **never** leave the process. There is no viewer, pixel, resource
request or input lane. The 96-byte aggregate is limited to bounded
counts and one numeric first-issue hint; the remaining seven issue fields
must be zero.

```sh
/usr/bin/python3 tests/monitor.py flow-sealed-build make -s -j1 \
  -f Makefile \
  -f tests/observer/build.mk \
  -f tests/isolated/build.mk \
  -f tests/isolated/paint.mk \
  -f tests/isolated/screen/screen.mk \
  -f tests/isolated/screen/lab/lab.mk \
  -f tests/isolated/screen/offline/offline.mk \
  -f tests/isolated/screen/offline/admission.mk \
  -f tests/isolated/screen/offline/measure.mk \
  -f tests/isolated/screen/offline/still.mk \
  -f tests/isolated/screen/offline/partial.mk \
  -f tests/isolated/screen/offline/bound.mk \
  -f tests/isolated/screen/offline/fixture.mk  \
  -f tests/isolated/flow.mk \
  -f tests/isolated/screen/offline/flow.mk sealed-flow
/usr/bin/python3 tests/monitor.py flow-sealed-check \
  /usr/bin/python3 -B -O tests/isolated/screen/offline/flow_sealed.py
```

Match every synthetic outcome against the ordinary control
`lilt-sealed-control` (no tracking interpreter) and `lilt-sealed-flow`.
The only permitted difference is the bounded disposition in the upper
16 bits of the first issue. Labels are diagnostic hints, not authorizations.
A fresh decision is necessary before any separately scoped real-origin
acquisition. No production path or public engine setting changes.

The synthetic indexed-read fixtures use the identical association and
96-byte output path. The sealed receiver accepts the existing finite
interface vocabulary and a bounded alternative code through 240 only for
the first prototype-read diagnostic. All other issue slots remain zero.
Compare the unmarked sealed build for *each* synthetic control; no ordinary
browser feature, public-data read or additional permission is implicit.

## Bootstrap order with synthetic data

Use the same serial build line as for `sealed-flow`, appending
`-f tests/isolated/screen/offline/boot.mk` before the target and
substituting `synthetic-order` for `sealed-flow`. Then run:

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
/usr/bin/python3 tests/monitor.py order-check \
  /usr/bin/python3 -B -O tests/isolated/screen/offline/boot_check.py
/usr/bin/python3 tests/monitor.py order-browser \
  /usr/bin/python3 -B -O tests/isolated/screen/offline/boot_compare.py
```

A build-generated SHA-256 table identifies only authored synthetic
transcripts. The address in that test envelope is a constant, **not** a
statement of provenance. The guest requires full, live, independently
checked script associations and one of these digests. It has neither
network nor viewer authority. Marked and ordinary realms must agree on
all existing aggregate behavioral fields, including dispatch, faults,
mutation counts and first issue. The additional five 32-bit words encode
bounded dispatch/catalog ordinal, observation phase and script kind. No
string, atom identity, source hash, byte offset, value, or address is sent.

At a computed global-property miss, the marked interpreter privately keeps
the already-resolved string atom. It compares that exact identity to
own properties of the global and to the separate global lexical environment
immediately before/after each admitted classic script evaluation, plus
a final snapshot. Only the supported first undefined prototype read can
be matched. At most 96 turns, 192 miss slots and 1024 compared atoms
are accepted; out-of-budget observations fail closed. There is no second
property-key conversion, getter, proxy trap, or source-text inference.
Presence does not prove identity of a writer, a usable value, or a
working API. A lexical binding is not an exported property. A value
created and removed between snapshots can remain invisible. The interval
after an evaluation can contain promises, parser activity and events.
The async queue is deterministic here, not a network timing simulation.

A separate private, headless Chrome run uses generated *files* under a
nonce policy. Compare matched classic execution order and deliberate
differences in which paths are permitted; do not call these WPT cases or
infer that a live site's missing code contains the hypothetical provider.
Fixtures with a single throwing consumer include an independent no-op
so the CLI's intentional single-script error exit cannot hide the issue.
