# Before remote script execution

The **packaged GUI and CLI do not execute remote JavaScript**. There is a
separate, opt-in [isolated page trial](../tests/isolated/README.md) that
runs anonymous, authorized static scripts in disposable Linux namespaces.
It is not a regular browser mode or proof of site functionality.
This is an engineering checklist, not a claim of site support or a security audit.
No user profile, passwords, input devices or existing browser sessions are needed
for these checks. Keep the ordinary :100 preview script-free during development.

## Release gates

1. **Origin and navigation.** Carry an immutable, normalized origin and a fresh
   document generation for every realm. Separate opaque local origins from HTTP(S);
   validate every redirect against the initiating mode. Never re-use a worker,
   storage partition, request or response after navigation. Confirm two synthetic
   origins and concurrent tabs cannot receive each other's results. Retest rapid
   navigation, stop, reload, history restore and renderer failure.
2. **Program acquisition.** A host-side loader, not the interpreter, resolves and
   validates URLs, response status, MIME, policy headers, integrity and origin on
   every hop. First implement same-origin HTTPS with default certificate checks.
   Reject rather than ignore unsupported script restrictions. Run controlled
   local fixtures for parser blocking, defer and error events; then async,
   modules and dependency order. A local file opt-in is never a network opt-in.
3. **Containment.** Fresh process and private pipes; no inherited cookies, file
   handles, credential stores, network, capture devices or unrestricted native
   APIs. Validate every output against a bounded schema; no navigation or
   privileged command from a text change. Test resource budgets and process
   teardown under synthetic workloads. Review the OS-specific isolation and
   dependency update policy independently; no automatic fallbacks on platforms
   where a reviewed sandbox is missing. Moving more untrusted HTML and image
   parsing out of the privileged UI remains a separate required hardening task.
4. **Browser APIs and policy.** A bounded task loop needs timers, microtasks,
   pause/visibility, cancellation and exception reporting. Build live DOM state,
   input events, URL, fetch through a parent broker, response streams and normal
   same-origin/CORS/credential handling. Enforce Content Security Policy (CSP),
   mixed-content and permissions policy; test each against two isolated fixture
   origins before any remote trial. Synthetic media defaults stay off. Real
   camera, microphone and screen sources require explicit user choice and a
   revocable visible indicator, never a test default.
5. **Performance and reliability.** Profile sustained rendering, background tabs,
   teardown and working-set growth at fixed content/viewport. Compare equivalent
   Lilt and Chrome workloads with separate clean profiles, no concurrent heavy
   jobs. Preserve pinned WPT and Blink results, custom controls and visual review.
   A passing local screenshot is not a security, site or speed certification.
6. **External validation.** Only after review, use a separate disposable
   unauthenticated profile with explicit opt-in for an ordinary public page.
   Never skip verification, solve access controls, impersonate support through
   flags, or substitute a scraped or alternate player for the requested site.
   Stop at sign-in or service challenges. Ordinary preview defaults stay separate.

## Implemented foundations, not a production grant

* **8edd2ea:** each document has a new generation and an immutable HTTP(S)
  tuple or opaque local origin. Policy and integrity checks are exercised
  on two transient loopback origins under HTTP and HTTPS. A test-only TLS
  trust anchor is attached to a private session only after confirming the
  normal trust store rejects the temporary certificate. No global changes.
* **872ea7b:** 144 synthetic single-page trials and two production negative
  controls. In this separate test build, external classic scripts may issue
  at most eight credential-free same-origin GETs after policy checks. Only
  small JSON or text responses are available, with a 16 KiB limit per reply.
  The worker has no socket access and the parent checks every request and
  redirect. Public GUI/CLI do not contain this test service. A matching
  URL corpus and raw HTTP echo verify path/query spelling, not all WHATWG
  URL behavior. This is not yet CORS, general CSP, modules, response streams,
  a browser fetch implementation or cross-realm isolation certification.
* **20cb32b:** URL and URLSearchParams with live query binding, string
  FormData and UTF-8 text codecs. Partial web interfaces, not the full APIs.
* **934c6b1:** on top of the earlier GET budget, the private trial accepts
  small binary responses and exposes single-use arrayBuffer reads. The
  156 trial documents plus two production negative controls cover four-part
  synthetic MP4/WebM reconstruction in memory. Separately, a trusted local
  page can build a finished multiplexed buffer and a user can start muted
  playback in the isolated decoder. Neither test covers a public media site.
* **f5202ad:** connect the local script element to real decoded frames and
  playback state, and observe the JS promise after the user click. The
  separate public Big Buck Bunny watch and search diagnostics found no
  working player, timestamps, results or usable search control. Both
  returned HTTP 200. See evidence/diagnostics/20261214-youtube/review.json.
* **3c223db:** independent audio and video buffers now join in the isolated
  packet worker. The file gate verifies 26 GTK states. Independently, 164
  private HTTP/TLS documents plus two production controls include exact
  packet-transport byte checks, not a public video interaction.
* **2fa45b1:** bounded DataView slices for media and text; incremental
  decoding of UTF-16, Big5 and selected single-byte encodings. The pinned
  encoding sample has 69/72 joint passes and three inconclusive cases.
* **411042d:** a separate private Lilt GTK binary connects the host script
  loader, integrity-checked script and initial-load-only network broker
  to a live media element. It fetches all synthetic track parts before
  playing. It checks 20 HTTPS requests on two ports, 13 GTK states, five
  color samples, clocks, and cleanup; not adaptive or public media. A
  separate decoder timing test covers positive and negative initial track
  delays up to five seconds, not drift.
* **fb95c6f:** the private actor and local pages share the same C Response,
  Headers, Blob and finite readable-body code. Network bodies remain bounded
  at 16 KiB per trial response with immutable headers and no credentialed
  requests. Of 69 local upstream Body subtests, 68 share positive outcomes
  with Chrome; both fail empty multipart FormData consumption as text.
* **6c59cea:** the private script broker now spans UI events. A lease
  holds the document identity and origin, immutable policy, per-document
  counters and private test trust, never a raw DOM pointer. One click
  fetched eight WebM parts. Two isolated tabs verified independent limits,
  cancellation during a slow reply and no late updates after navigation.
* **60714c7:** process-isolated local incremental decoder. Synthetic
  fragments reached frames and dummy sound before all input was available.
* **4fa4fe7:** in-realm control for default ReadableStream, backpressure,
  reader handoff, cancellation, and binary Response aggregation. The pinned
  stream subset had 57/66 strict shared passes (eight zero-assertion
  cases, one Chrome failure). Not a live response transport or BYOB.
* **adc7176:** Isolated progressive decode and paced presentation now connect
  to single-buffer synthetic HTTPS pages and ordinary opt-in local files.
  Real user clicks drove playback of MP4 and WebM before end-of-stream.
  The clock stops when input runs dry. Separate tracks still wait for all
  data, and pre-seal playback is muted. No general remote script or media.
* **64826f3:** Request, Abort and live response-body cloning in the isolated
  realm; support for explicit cancellation in the private origin test runner.
  Request metadata never grants network permission. The test runner still
  brokers only validated local same-origin GETs; public pages have no JS.
* **edeaeb4:** separate audio/video SourceBuffers now advance before the last
  segment in private GTK and ordinary local-script trials. Independent bounded
  queues stop the presentation clock while either active track waits. Audio
  samples are consumed in memory; no real speaker or web player is involved.
* **0cf072e:** module graph execution (including shared bindings and cycles)
  with explicit entry/preload URLs, bounded promise jobs and deferred timing.
  Reviewed fixture labels still distinguish private test-only origins, production
  network navigation, and explicit local files. No automatic imports outside
  the declared catalog. No public script activation.
* **cdfdf58:** the private request broker checks the page origin against
  exact or wildcard response grants on every cross-origin GET. CSP connect
  restrictions still intersect, redirects stay in the controlled origin set,
  and requests requiring credentials or preflight remain denied. The paired
  fixtures exercise 84 additional documents (304 total); this does not
  enable public script execution or open arbitrary network access.
* **2a3dcf8:** the standalone app and isolated GTK broker both check
  seeking into a not-yet-decoded prefix, paused rewind, and replay from
  retained buffers in synthetic MP4 and WebM with muxed and split inputs.
  This is one continuous range, no public player or general streaming claim.
* **c456a8e:** GTK visibility lifecycle and pending-task reconciliation;
  suspension of background timers/animation frames; listener cancellation,
  dependent signal propagation and timeout cancellation on the same bounded
  scheduler. Verified in controlled script realms and selected WPT tests.
* **354eb9e:** 230 local bridge contracts; bounded page error reporting,
  listener / timer / microtask isolation, and GTK log reset on navigation.
  Errors stay as untrusted per-page text; not a remote-script grant.
* **224a04e:** The worker checks ABI, document ID, kind, sequence, byte length
  and bounds before reading active nodes or attached media. The private test
  runner withholds scripts after dropped attributes, truncation or incomplete
  input. It preserves externally accepted source bytes, including whitespace.
  In its separate pinned VM build the string compiler refuses eval and all four
  function constructors. This is only part of CSP, not a general policy engine.
* **872334e:** Shared batch deadlines propagate parent cancellation. The resource
  ledger charges decoded bytes during IO (including failed reads), declared
  redirect bodies and per-hop capacity. Expired script batches never publish
  partially acquired programs. Tested in controlled HTTP and TLS fixtures.
  Coded timeline range snapshots are not playback or site-level proof.
* **fdcfa66:** One bounded document policy for default, image, style element
  and attribute, script element, media, connection, base and form decisions.
  Headers and meta restrictions intersect. Exact origin/scheme sources,
  inline style nonces and SHA-256/384/512 digests are supported. Unsupported
  paths and wildcard subdomains cannot grant access. Earlier meta timing,
  dynamic policy insertion, reports, frames, non-HTTP origins and the full
  CSP vocabulary remain incomplete. The separate private script gate still
  requires a supported response policy and its own credentials-free origins.
* **412d485:** No-execution aggregate diagnostic on ordinary public HTML:
  watch had 40 classic inline programs totaling 1,421,920 bytes and seven
  same-origin external references. Search had 32 inline totaling 1,211,786
  bytes and seven same-origin references. This exceeds that build's 24-program
  and 131,072-byte envelope before any external sources are fetched. Static
  source-list checks are not script permissions. No playback or search success.
* **902bac3:** private HTTPS classic bootstrap accepted verified inline nonce
  or hash plus integrity-checked external script and a newly constructed
  non-submitting button. Two origins exercised the native media path with
  synthetic segments. These controls are not a website reproduction; no
  public script execution, sign-in or bypass is involved.
* **de8c29d:** host streams source slices, worker allocates the exact sum
  after validating the document. Hard ceilings are 96 programs and 4 MiB;
  aggregate fetch, parser, CPU and VM limits remain separate. Generated
  1,421,920- and 1,211,786-byte inline corpora plus seven small siblings each
  passed ordered execution and disabled-mode controls. These match measured
  inline sizes only; actual external payload sizes and compatibility remain
  unknown. No remote JavaScript is granted by this change.
* **9029fb0:** generated videos use validated document-relative wire
  identities on both CLI and interactive paths, with connected ancestry
  and no crossover to a synthetic camera preview. Width, height, controls
  and playsInline reflect between the local DOM and renderer. Two private
  HTTPS trials and four local cases checked dynamic creation. Attaching a
  source is not autoplay permission.
* **bf1c2c4:** added a test-build-only end-of-task classic-script loader
  with four dynamic requests per document and 1 MiB per source. CSP for
  scripts is independent of connect-src; external sources require same
  origin, status, MIME, redirection, byte and SRI checks. A generated WebM
  controller loaded by a private bootstrap handled a click and playback.
  This is batch semantics: connected script elements are scanned in order,
  not captured at insertion, and script tasks precede queued fetches. No
  general HTML task loop, remote execution or autoplay permission.
* **bcd84b6:** Synthetic Vorbis two-mode timing with a separate video track
  crossed the private HTTPS/GUI playback path: visible red then blue before
  final input, held playback, seek and replay. Dummy sink only; bounded fixture
  profiles do not establish streaming-site compatibility.
* **1d68af0:** Readiness precedes document transfer. Each script turn now
  has an independent host deadline shared across network I/O and replies;
  cancellation revokes the process, and idle helper exits clear synthetic
  grants and video. Failed program loads charge cumulative bytes and hops.
  This does not attest the binary or authorize a public script trial.
* **0497c9a:** The parser consumes the network markup and supplies a bounded tree and
  prior-parent links. The host validates source ranges; CSS parsing and layout
  remain host-side. PNG/JPEG codec helpers cannot open files or destinations,
  while trusted local files and internal pages retain the direct scanner.
  This is not full browser process isolation or approval to run public code.
* **32b76d9:** Network documents cannot receive device grants. PermissionStatus updates
  synchronously reflect host-selected synthetic grants in the local input lab.
  Permissions-Policy support covers the capture subset of top-level documents
  only. In private fixtures, script insertion freezes source and integrity on
  connection, then the broker dispatches script and data tasks in submission
  order; this is not a general asynchronous event loop. The six-second VP9
  fixture verified the controller, not yet browser-surface playback.
* **cac5d71:** The private test adapter also accepts finite same-origin HTTPS byte windows (up to 128 KiB each, 32 per document) with validated 206 and byte counts, no encoding, and body/metadata delivered to the isolated interpreter. The synthetic player pins URL, MIME, length and ETag from its manifest; the server independently checks the ordered payload hash. A changed representation stops that player before appending the changed bytes. This is not an origin-authentication mechanism, and independent Fetch requests need not share one representation. Real 1280×720 GTK frames, stall, resume, and timed PCM were verified on a private origin, not on a public watch page. Keep production remote scripts off.
* **f611db4:** A PageSource owns its response and session throughout each GTK navigation (including cancellation and parse rejection). Main-document HTTP and HTTPS requests have a 20s aggregate wall limit in addition to the transport's per-operation timeout. Fixture TLS scope now covers its dependent stylesheet, image, poster and script loads; ongoing script turns still have their own cumulative lease. Synthetic local sources end on hide and minimize. Public HTTPS grants remain unavailable and scripted forms or cross-origin redirects are not generally approved for remote execution.
* **7ac17ca:** Separate tests/observer/ replays only exact digest-pinned synthetic transcripts. No network, UI, credentials, inherited environment or media decoder capability is needed; fixed aggregate returned from an OS-restricted single-use process. Reused markup/policy, script and DOM commit code; this does not cover external origins, general policy handling, presentation or real-site interactivity. Keep these gates independent.
* **1f492e8:** The separate C test broker can supply one digest-pinned two-response synthetic transcript to isolated C observer instances via an external test harness. It authenticates the loopback TLS fixture and predeclared policy and payloads, denies redirects, cookies, refresh, representation changes and oversize data, and honors cancellation or a 1.5s overall deadline. Both normal and optimized test modes verify the executable identity before transfer, an exact aggregate, unique connected mutation target, unchanged control and complete process teardown. These partial-transfer tests do not establish post-dispatch cancellation. See evidence/standards/broker51.json. Production remote execution remains off.
* **f8372e4:** Page-local MutationObserver registration, attribute filters, character data and child-list queues, transient subtree watches and microtask delivery. Fixed queue, callback and tree bounds; no new host authority. Selected upstream DOM mutation comparisons and synthetic custom checks via tools/wpt-mutation and tests/mutations.py. No public JavaScript or player verification.
* **5b805ba:** Autonomous custom elements, stable Attr nodes and observed state now mount the private HTTPS WebM player. A detach/reconnect and MutationObserver jointly gate the SRI controller. This does not authorize public scripts or host-device use. Next, exercise import of inert player templates before extending composition.
* **0085400:** Bound inert template ownership and import into a controlled player are proven; shadow/slot composition and full parser compatibility remain partial. No public script execution, live video, chat or search milestone.
* **b604c48:** Template integration extends through a scoped shadow root, named control slot and composed event, with visually checked synthetic projection; style encapsulation, focus, scalable asynchronous tasks and full parser coverage remain incomplete. A larger private GTK inventory and independent paint isolation are next. Do not enable public scripts.
* **43c5d17:** Public watch/search rechecked on b604c48 production binary with network scripting off; no stream or results. A separate GTK fixture reproduced coarse source volumes, not the site or code. Keep both data sets separate.
* **6159b95:** Opt-in headless test only, never a packaged switch. Independent script layers, exact nonce match, disabled string sinks, no subresource authority, separate Linux user/network/mount/IPC/UTS/PID namespaces. Pre-input seccomp, empty environment, executable/read-only libraries only, two anonymous pipes, alarm and limits verified. No general live scripting release, player or search-result claim.
* **b127219:** Isolated entry trials now run approved first-party static scripts.
  A v3 no-JS scanner hints only document offsets; the host validates a frozen
  source identity, path and nonce before anonymous HTTPS. A v4 private realm
  verifies origin, response, SRI if present, and per-layer authorization on
  replay. Static source only; dynamic requests, media and device APIs remain
  closed. The public pages execute, but neither results nor playback work.
* **Next:** advance streaming, task execution and policy-enforced resource
  loaders using controlled fixtures. Keep WPT and visual regressions in the same work
  cycle. Keep profile isolation and independent containment and permission
  reviews ahead of each expansion of the remote trial. Never patch around a
  site's requirements.

### 2026-12-14 · shared APIs and anonymous entry replay

The disposable, ordinary HTTPS watch/search replay now has navigation timing,
tree traversal, XHR construction, and shared Window / Document / Element
prototypes. A separate private synthetic build checks XHR state, abort, reuse
and delivery. **The anonymous renderer cannot send these GETs.** A missing
property diagnostic is a hint only; never infer a permission, universal
compatibility or functional outcome from it. As of the [18:36 UTC diagnostic](../evidence/diagnostics/20261214-isolated-entry/interfaces.json),
the first reported error on both routes was an undefined prototype during
script 7; the receiver was not established. Host denial of one script resource
per route outside the asset grammar is separately recorded. No challenge
bypass, signed endpoints or public requests issued by JavaScript.

Before any interactive player trial, establish the script owner and resolve
the missing standard API. Then validate ordinary parser-owned and dynamic
resource lifecycles on controlled pages; authorize only resources permitted
by origin, effective policy and response metadata. Media requests require a
bounded, independently reviewed broker and a clear playback policy. A genuine
search result or advancing public player will need actual rendered evidence,
not just a count of elements or a committed frame.

## Real-site milestones (priority order, all pending)

- **YouTube:** in addition to the above, working script loading, media element and
  event APIs, buffering, independent demux/decode, synchronized audio and video,
  seek, and streaming/MSE where used. Start with an ordinary public, non-DRM
  video. The same real player must show visible advancing frames and playhead.
- **ChatGPT:** only public guest use if offered. Verify a harmless synthetic
  message and a genuine response in the same thread. If a sign-in is needed,
  arrange user takeover; do not collect credentials or attempt a workaround.
- **Google:** the browser must receive real results after a user-visible query
  entered and submitted on Google, not merely display an HTTP response,
  re-enable prompt or intermediary page.
- **TikTok:** normal public feed interaction and actual media playback
  after the preceding milestones. Stop at access or login requirements.
- **X:** ordinary public content and navigation without borrowing any
  session. Account-required actions are not part of this test.

For each first YouTube, ChatGPT and Google success, preserve three distinct safe **application-window**
frames, exact UTC/Pacific timestamps, elapsed from the original request, commit,
conditions, and verification in evidence/firsts.json. Before changing the
preview, capture the YouTube watch page before Play and two visually distinct
frames with increasing, nonzero in-player timestamps. Record the actual sink:
no audio, timed dummy samples or verified audio. Keep search diagnostics separate. Exclude sensitive content,
other windows and credentials. See evidence/index.md.
