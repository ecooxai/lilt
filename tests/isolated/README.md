# Opt-in Linux document trial

Separate from Lilt and the managed preview. No regular browser build can activate this
experiment. The shipping GUI remains unchanged. The test broker uses ordinary anonymous
TLS GETs at the two literal public non-account endpoints in targets.h. No account, proxy,
private profile, redirect following, dynamic scripts, navigation, streaming or device
capture. Nothing derived from script execution influences a request.

The page is held only in memory. The interpreter and parser run inside a fresh bubblewrap
user, PID, IPC, UTS, mount and disconnected network namespace with a read-only executable
and system library tree. The launcher verifies the executable, namespaces, file
descriptors, empty environment, rlimits and seccomp before sending any page bytes.
No host home, devices, display, DNS or other sockets. The worker has only two pipes,
RLIMIT_AS 256 MiB, RLIMIT_CPU 2s, a 3 s alarm and a separate launcher deadline.
Final results contain only validated fixed-size groups of counts and phase flags. The result
is diagnostic evidence, not a GUI, site support, or a playback milestone.

The first program handles only static inline classic scripts. Every eligible source
must carry an explicit matching nonce and pass each applicable policy, not just the
first or most permissive directive. Unsupported string sinks are denied. No callback
can fetch a resource. Each launch first requires its full synthetic suite, including
the same fixed authority with a conflicting second policy. Preserve CSP exactly, even
on failure. These checks establish the stated boundaries, not complete CSP, Trusted
Types support or a reviewed production sandbox.

The v3 preflight scanner has no JS. It returns only aggregate counts and at
most seven static opening-tag positions within the exact original response.
The launcher validates those hints independently against the immutable document,
authority, response digest and script syntax. Only conventional same-origin
HTTPS classic .js paths without query/fragment may be requested by the separate
credential-free broker. Each active CSP layer must independently permit the source;
strict-dynamic cannot be satisfied by a host expression. A v5 replay validates
each immutable ordered record again, including MIME and integrity when supplied.
The sandbox never requests a URL. Combined delivery has a 12 MiB ceiling, 8 MiB
per external body, 2 MiB per document, and a 22-second total acquisition deadline.
The test checks failure cases on known synthetic inputs before any live acquisition.
A fixed 96-byte response includes up to eight diagnostics (dispatch ordinal,
exception family, nearest standard API label and frame kind). The worker reads
only the stack data property of native errors, never invoking a custom stack
getter, and permits only a fixed table of numeric labels out. This is a hint
about the likely failure area, not proof that a named API is faulty. No trace,
location, raw URL, response body or console text is returned from the realm.
Neither version supports arbitrary URLs, JS-initiated resource loading, site
navigation, actual rendering, or media access.

Build from the repository root. Linux x86_64 requires bubblewrap, unprivileged namespaces,
a readable /proc on the host and the normal Lilt build dependencies.

```sh
/usr/bin/python3 tests/monitor.py entry-build make -s -j30 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk isolated-page isolated-bundle
/usr/bin/python3 tests/monitor.py entry-controls /usr/bin/python3 -B -O tests/isolated/probe.py
/usr/bin/python3 tests/monitor.py bundle-controls /usr/bin/python3 -B -O tests/isolated/bundle.py
```

A separately authorized `--live` adds one public watch/search pair, not global browser
settings. Inspect the numeric-only result in tmp/isolated-{page,bundle}.json. A completed realm
can still have errors, lack its dependencies or fail validated mutation commit.

### Paired missing-interface diagnostic

`make -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/lookup.mk lookup`
builds a separate, disconnected Linux QuickJS probe. The ordinary browser and
entry VM are unchanged. Run `/usr/bin/python3 -B -O tests/isolated/lookup.py`
inside the normal resource monitor for offline verification. Entry access
requires the same explicit opt-in as bundle.py.

The probe sees a **closed vocabulary** of standard, capitalized globals. If
such a property is absent on the global object within six property lookups
before an undefined prototype receiver, the bounded report may suggest a
recent correlation. More distant reads are labeled "same dispatch only". This is not a diagnosis; earlier assignments, private objects
and accessors returning undefined need not trigger a hint. The ordinary
and counter-only realms must agree on all phase totals and the reported
issue order for the identical immutable bytes. Neither raw strings nor a
property trace leave the process. The corpus includes positive, accessor,
unrecognized-name, intervening-read and present-constructor controls in
addition to the normal isolation and manifest acceptance checks.

### Paired isolated engine checks (diagnostic only)

`dual.py` tests both independently confined runtimes against identical
synthetic payloads. The separate fingerprinted V8 path checks non-executable
address reservations, mapped memory ceilings, process identity, two pipes
and confinement before input. The public-entry option is not part of any
build, browser preference or regular gate. A missing or malformed frame is
not a zero-error run. The December 14 watch observation from V8 had no
validated result; no public V8 retest or larger scale trial is planned.
Do not infer ordinary web access, media or sign-in from any phase total.

### Exact synthetic pre/post paint

`paint.mk` builds a standalone test target, not a browser setting. Linux,
QuickJS, 800×600, Cairo CPU. No live mode. The only accepted input is a
fixed SHA-256 of one local synthetic response (including its origin,
MIME type, CSP and exact bytes). The process uses the same disconnected
entry profile as the ordinary observer: check executable identity,
namespaces, pipe descriptors, denied filesystem/device/socket probes,
time and memory limits and successful teardown. It renders in memory.
Neither pixels, logs, titles nor arbitrary strings leave that process.
No fonts, decoder, GPU broker, player or network requests are involved.

Run from the project root on a clean, provisioned Linux desktop build,
with no DISPLAY or WAYLAND_DISPLAY set and unique log names:

```sh
/usr/bin/python3 tests/monitor.py paint-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/paint.mk isolated-paint
/usr/bin/python3 tests/monitor.py paint-check /usr/bin/python3 -B -O tests/isolated/paint.py
```

The existing layout-free observer must reject this script before the
title and class change. The pinned variant verifies a pre-dispatch frame,
then passes the renderer's box and computed-style snapshot to the same
script. A Promise after the geometry checks reveals a synthetic scene.
The post-commit frame and the prior frame must each match its full RGB
pin; mismatch fails the check. Two fresh workers must agree. Four changed
response records must stop before parsing. The comparison images under
`tmp/paint-proof/` are separate offscreen Lilt CLI renders of the **known
local** fixture (scripts off/on), not screenshots taken from a public site,
the sealed worker, or any desktop. There is no playback claim. RGB pins
are environment-sensitive: review a renderer change before re-pinning.

### Prototype-receiver category controls

`receiver.mk` creates a separate QuickJS-only, script-delivery comparator.
The default experiment is unchanged. To check the synthetic controls:

```sh
/usr/bin/python3 tests/monitor.py receiver-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/receiver.mk isolated-receiver
/usr/bin/python3 tests/monitor.py receiver-check /usr/bin/python3 -B -O tests/isolated/receiver.py
```

Same script bytes, same two pipes, built-in limits, namespace checks and
96-byte response. The additional worker may only substitute a fixed hint
for an otherwise unidentified undefined-prototype report: identifier,
member, bare global member, bracket, bare global bracket, parenthesized
expression/call, or unlocated. Check both inline and external fixture
programs. No raw property names, coordinates, stack, page output, network
authority or metadata about individual documents are exposed. It does
not interpret page names or query JS properties. When no expression
maps, only the currently dispatched program's inline/external role is
known, not the throw site. This bounded lexical heuristic can be ambiguous;
a hint is not evidence of which web API or dependency actually failed.
All phase totals and error order must match the unmodified comparator,
including tests for unrecognized and unrelated keys. The harness takes
no URL or live parameter. It is not a public rendering path.

### Offline source-only vocabulary

`inventory.mk` is a separate C analyzer built from the trusted parser,
same policy checks, and the fixed classic-script dispatch ordering.
It links neither the browser JS workers nor a JavaScript runtime. No code
from the document or catalog runs. Only external code scheduled through
the seventh classic entry is classified, with caps on source bytes,
lexemes and call matching. The selector is a measured compatibility
checkpoint, not a rule for navigation. The tests accept no URL or live
argument and use generated input only.

The comparison vocabulary contains the 115 names from interfaces.inc
that did not have a constructor prototype in our isolated local workers
on 2026-12-14 (including NodeFilter, correctly an object rather than a
constructor), plus five ordinary global API labels. Four fixed flags per
name distinguish reference in an earlier or current source, explicit
global member syntax, and a short syntactic association with a prototype
access (assignment, simple alias, direct formal parameter or bare name).
No application-defined name, raw source, token value or URL is reported.
These are limited lexical hints, not a JS parser, proof of call execution,
variable binding or missing API causality. Namespaces, shadowing, regexes,
templates and computed properties may defeat or confuse the heuristic.

```sh
/usr/bin/python3 tests/monitor.py inventory-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/inventory.mk isolated-inventory
/usr/bin/python3 tests/monitor.py inventory-check /usr/bin/python3 -B -O tests/isolated/inventory.py
```

### Locating an unrecognized prototype receiver

A separate **QuickJS synthetic diagnostic**, not an application permission.
Its mixed inline/external fixtures run in the same disconnected, preflighted
box as the baseline. The exported 96-byte structure is unchanged. At most
the first issue can receive a fixed syntactic hint. This uses the same
native error coordinates as the baseline. No JS value is inspected, no
getter or function invoked again, and no page-chosen identifier, stack,
argument, byte offset or source text crosses the boundary.

- Recognizes some simple local assignments, explicit formals and directly
  called functions, standard-spelling or other global references, members,
  calls and simple computed keys. Only exact entries in the existing
  216-name interface table may be reported by name.
- Looks for direct assignment syntax in the **scheduled** program order.
  Prior/later/both/none/incomplete describes candidate statements, not
  observed execution, mutation, dependency ownership or causality.
- Per invocation: up to 1 MiB lexical input, 512 KiB per source, 130,000
  tokens per source, five alias steps. Conservative on unsupported forms;
  regexes, scoping, aliases, conditional logic and templates can confuse
  the lexical subset. It is not a JS parser or a general debugging API.
- The fixture driver has no live flag, network input or arguments. It runs
  the same bytes through both workers and demands equal dispatch, phase,
  commit, fault family and fault order. In one A/B case only script defer
  changes; blocking execution must commit the ready state. That example
  does not diagnose any website.

```sh
/usr/bin/python3 tests/monitor.py lineage-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/lineage.mk isolated-lineage
/usr/bin/python3 tests/monitor.py lineage-check /usr/bin/python3 -B -O tests/isolated/lineage.py
```

### Independent prototype-read controls (synthetic only)

The lexical categories above are not enough to distinguish member access
from a captured, computed or argument receiver. Build the separate test copy
of the pinned QuickJS policy source with the command below. It does not
replace either installed engine. The test copy checks the input digest and
required insertion points at build time; any dependency change requires a
new review. A new throw clears its numeric marker. At an undefined
`.prototype` access it remembers the **immediately preceding instruction
family** within the call frame, not a variable name, value, object, stack,
caller or arbitrary identifier. Only the first applicable error may carry
the extra fixed hint in the existing 96-byte frame. This is not general
value-flow tracing. Optimizations, continuations and non-adjacent producers
can leave the family indeterminate or uninformative.

The script has no external input or live flag. Each generated case is
compared with both the ordinary isolated worker and the lexical one;
the only permitted difference is the extra category. Chrome independently
loads the same inline program and local script ordering in a disposable
profile. Throwing cases are inline on **both** sides; Chrome mutes errors
from other file URLs. Chrome reports only whether the error is a TypeError;
Lilt reports its undefined-family code. These are coarse outcome classes,
not equivalent exception introspection. An intentionally missing interface
tests that the comparison can identify a real difference. The delayed vs
synchronous provider pair is a timing control, not evidence of how any
external application failed. The cases are not WPT.

```sh
/usr/bin/python3 tests/monitor.py operand-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/lineage.mk -f tests/isolated/operand.mk operand isolated-lineage
/usr/bin/python3 tests/monitor.py operand-check /usr/bin/python3 -B -O tests/isolated/operand.py
```

### A sealed interactive session

Only the fixed two-resource transcript assembled by `session_fixture.py`
is accepted in this profile. Its digest covers the complete response records,
including URL, policy, markup, schedule, SRI and controller code. The first
render establishes the geometry. An inline model and a deferred script with
integrity then occupy one disconnected QuickJS realm. The browser checks
real control hit-testing and toggling at the host point (640, 509), an inert
neighbor, page visibility transitions, input ordering and Promise settlement.
The action loop consumes exactly five checked in-memory actions and validates
the original ABI and document sequence for the initial and subsequent
DOM records, rejecting capture, stream, or network activity. The outer
harness still receives only the usual 96-byte fixed result, not an image.

Two clean executions must match **all** 800×600 RGB pixels at each of seven
states, including the first pre-script surface, and independently rendered
no-script CLI reference states. The CLI images are expected states only,
not screenshots of a live session, a working player or media playback.
Eight narrow malformed fixture variants must stop before dispatch.

```sh
/usr/bin/python3 tests/monitor.py sealed-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/paint.mk -f tests/isolated/session.mk isolated-session
/usr/bin/python3 tests/monitor.py sealed-actions /usr/bin/python3 -B -O tests/isolated/session.py
```

### Dedicated GTK display transport for the same fixed fixture

Two separate executables, neither part of the browser package. Only
`build/isolated/visible/lilt-screen` loads the pinned 6,855-byte response
payload. Its private root, zero capabilities, no devices, seccomp, disjoint
network, CPU/address-space/descriptor limits and two-pipe handoff are checked
before any page data. This executable is separate from the numeric observer.
It cannot load a URL, choose a file, access X, decode media, request an input
device, or act on any command line. It does not contain a site switch.

The disposable GTK presenter has no web runtime. It opens a **new private
Xvfb** with a fresh authority file rather than using a desktop. Its own
namespace has no host home directory, device nodes, network interfaces
except disconnected loopback, or outside display sockets. This is not a
general portal for untrusted RGB. At every frame the C renderer, test driver,
and GTK side independently verify the exact surface against a reviewed
sequence of SHA-256 pins. Another independent check reads back the mapped
window and verifies all 480,000 pixels in each captured PNG.

The fixed handoff uses 32-byte host-order envelopes on the same Linux machine:
magic, schema, fresh per-session 64-bit token, ordinal, and three fixed
unsigned fields. Only six contiguous, uncompressed RGB surfaces (800×600,
1,440,000 bytes each) can be emitted, with at most one pending frame. Three
native actions can be encoded: hit the declared checkbox, suspend or resume.
There is no freeform keyboard, wheel, capture, text or file protocol.
A separate X11 driver supplies the native input rather than a DOM injection.
The GTK presenter drives the same in-guest control path as the offline
session; test F7/F8 transitions exercise the page's hidden state, not a
claim of production tab management. The renderer and GTK processes are
short-lived. This is not a remote web app, decoder or media playback.

```sh
/usr/bin/python3 tests/monitor.py visible-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/paint.mk -f tests/isolated/session.mk \
  -f tests/isolated/view.mk isolated-view
/usr/bin/python3 tests/monitor.py visible-window /usr/bin/python3 -B -O tests/isolated/view.py
```

### Fixed provenance labels, test interpreter only

`flow.py` authors its own programs. No switch accepts a file, URL or
third-party source. Build using **serial** compiler jobs here because
three concurrent interpreter/DOM translation units tripped the
sustained-PSS-growth stop in the monitor. Keep all thresholds active.

```sh
/usr/bin/python3 tests/monitor.py flow-copy make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/flow.mk build/isolated/qjs-flow.o
/usr/bin/python3 tests/monitor.py flow-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/flow.mk flow
/usr/bin/python3 tests/monitor.py flow-check /usr/bin/python3 -B -O tests/isolated/flow.py
```

This runs two private QuickJS workers on each authored byte stream and
Chrome 156 on independent local-file counterparts. `flow_copy.py`
validates the exact SHA-256 of the existing policy source before
generating its own file in `build/isolated`. No public, normal, or V8
worker links this interpreter. There are no changes to JSValue,
properties, globals, or their results. Each label is a side record
associated with a live ordinary bytecode frame. Bounds are 48 such
frames, up to 192 direct locals and 32 argument positions per frame;
only the final supplied argument of a direct call has a producer label.
When an undefined value is consumed by a direct `.prototype` field
instruction and the exception is reported first, report just the
preceding operand kind plus a finite source label, if available. A
fresh throw clears the tag. No new JS evaluation, reflection,
exception formatting, URL, stack or caller/variable names.

A recognized API label means that a normal interpreter read found **no**
property with that exact fixed spelling on its own global and prototype
chain, and the supported propagation hooks connected it to the read.
It is not proof of a whole site's required API, standards semantics,
or causation of missing content. The fixed list in `interfaces.inc`
is never populated from a page. Unknown names collapse to a single
bucket per read form. Getters, detached closures, indirect references,
optimizations, async and transformed values can make a result
indeterminate. Unsupported transitions do not warrant a guessed
dependency. Timing and memory budgets can differ for this diagnostic;
compare the normal worker before making any behavioral claim.

See [the sealed receiver](screen/offline/README.md) for a separate,
no-display, inert-data-aware test using the same private descriptor.
These are project fixtures, not WPT, a production feature, or evidence
of user-visible playback.

### Indexed reads

The three bracket-read opcodes use a pinned private specialization of
the existing property helpers. The helper receives a local disposition
pointer; nested getters, coercions and Proxy traps cannot overwrite an
outer read's disposition. The standard-name classifier runs only on an
ordinary **miss**, after the normal property chain is exhausted and before
the interpreter releases its already resolved property atom. It matches a
name only if the receiver is the current realm global itself, not an
ordinary object, prototype, proxy, symbol or data property. An unrecognized
global key stays unknown. No second lookup or key conversion is performed.

Finite alternative dispositions distinguish an undefined data property,
a missing index, a plain object member miss, a dense array entry, a missing
array member, typed-array bounds, symbol, primitive, accessor and exotic
cases. These categories do not reveal the key, value, numeric index,
source or receiver itself. A data miss is not an automatic instruction
to add a browser API. A fixed interface hit only nominates a compatibility
candidate for an independently tested normal binding.

### Distinguishing a missing property from a missing source

The [sealed startup-order controls](screen/offline/README.md#bootstrap-order-with-synthetic-data)
are pin-only, offline, and compare behavior against an unmarked interpreter.
A declaration in an unread external is **not observed**. A script rejected
by this diagnostic's conservative path grammar need not be rejected by a
browser: its `.js` suffix, path, and query restrictions are local choices.
Compare separately against a private, HTTP MIME-aware loader. Do not infer
what any unacquired script would provide, or add a platform global to fit
a guess. Both ordinary browser permissions and the static catalog remain unchanged.
