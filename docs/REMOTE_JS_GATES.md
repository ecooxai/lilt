# Before remote script execution

Lilt currently parses remote documents but **does not execute remote JavaScript**.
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
* **Next:** advance media-element events, multiple tracks, streaming,
  task execution and policy-enforced resource loaders using
  controlled fixtures. Keep WPT and visual regressions in the same work
  cycle. Complete independent containment and permission reviews before any
  real remote script trial. Never patch around a site's requirements.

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
conditions, and verification in evidence/firsts.json. Exclude sensitive content,
other windows and credentials. See evidence/index.md.
