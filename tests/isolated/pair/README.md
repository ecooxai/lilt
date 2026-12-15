# Offline two-guest dispatch gate

**Synthetic only.** This offline integration test runs ordinary C Lilt DOM
code and the bounded QuickJS worker on locally authored classic scripts.
It does not load public pages and cannot take a URL. In particular this
target neither links the live acquisition broker nor changes the diagnostic
catalog, the packaged workers or the user preview. It has no viewer, media
feed, device, credentials or writable guest filesystem.

## Run

Linux x86-64 requirements: the existing Lilt development and QuickJS
dependencies, bubblewrap, the trusted local `libsodium.so.23` runtime
(Ed25519 via its C ABI), Python 3 and GNU make with grouped targets.
Use a fresh label and verify each monitor before starting the next command:

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
export CARGO_NET_OFFLINE=true
/usr/bin/python3 tests/monitor.py pair-build make -s -j1 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/pair/build.mk offline-pair
/usr/bin/python3 tests/monitor.py pair-check /usr/bin/python3 -B -O tests/isolated/pair/run.py
```

The report in `tmp/pair-report.json` records exact executable identities,
the pinned input-set digest, fixed outcomes and the separately labeled
numeric-only assessor controls. The generated verifier and detached
signatures live together in ignored build output. A new signer on a fresh
build intentionally produces a new guest hash. It is not a release
signature or an assertion of origin.

## What the test actually does

1. **Prepare finite inputs.** `keys.py` checks a predeclared SHA-256 over
   all synthetic bytes, then signs that set, including explicitly authored
   refusal controls. The guest receives only the verification key in its
   binary. No arbitrary signing argument, live packet or command is
   supported. Both roles use the *same* executable. Role A has no body,
   executable URL, response authorization or content digest for the
   candidate. Both copies still expose the original descriptive src in the
   DOM. Role B differs only in the authorized candidate resource in a valid
   pair. The location is fixed to the reserved `lilt.invalid` name.
2. **Check the process boundary.** Each arm starts behind the existing
   unprivileged empty-environment two-pipe observer boundary, disconnected
   namespaces and seccomp. The parent verifies file identities, nested PIDs,
   exact pipe ownership, limits and namespace state before input and again
   after preparation. The same parent-owned 2.4 s pair deadline covers
   both guests, all exchanges, process exit, reaping and a host-only
   assessment, with no resets. Existing 2 s CPU, 256 MiB address-space and
   3 s wall limits remain; individual VM budget 180 ms. Per-arm data is
   capped at 32 KiB and seven original slots. This is not a scale test.
3. **Check independent readiness.** The guest verifies the signed packet,
   role, challenge and expiry, validates a complete single-policy synthetic
   document and exact classic asset mapping, re-parses the HTML, checks
   each original slot, stages the real DOM and validates the descriptor
   frame. An omitted candidate has a zero-width code span. The parent
   independently checks each PREPARED receipt against its own common
   byte projection of original tags, policy, phases and every common source.
   The full common digest must match between roles. Private random session,
   per-arm challenge, deadline and separate one-use HMAC keys bind the
   receipts and GO to these exact pipes. The private pipe is trusted at
   bootstrap; HMAC alone would not authenticate an untrusted transport.
4. **Do not evaluate before the barrier.** Only after *both* checks
   succeed may the supervisor release a GO to each arm. EOF after the
   exact GO is mandatory. Both results must be authenticated, complete,
   in vocabulary and fully reaped. The temporary launcher is a child
   subreaper; it waits for its own tracked helper exits inside the same
   deadline. If communication fails after either release, discard both;
   this is a two-phase authorization rule, not an atomic OS scheduler.
5. **Classify by original identity.** The C realm boundary records for
   each original slot: declared phase (sync, defer, async), actual start
   rank, terminal disposition (unreached, returned, faulted, inert), and a
   finite issue family. The specific family is a coarse classification of
   the existing direct-throw report in these known fixtures, not proof
   of a missing global or provider in an arbitrary program. No exception
   text, source, identifier or stack is reported. A committed DOM marker
   independently checks the final collection, sibling order, current
   script and intended read effect.
6. **Apply vetoes first.** `judge.c` chooses the earliest applicable
   consumer in A by original slot *before* considering B. Unknown,
   incomplete or inconsistent structural data cannot be credited.
   Missing attempts, asynchronous ambiguity, earlier common faults or
   candidate faults override apparent improvements. A later provider can
   exclude earlier synchronous provision, not all asynchronous influence.
   A successful read is only consistent with the added earlier dependency.
   An unrelated later failure is not a successful page. The external test
   independently recomputes every authored trajectory after assessment.

## Scope remaining

The suite includes 18 two-realm cases, 14 signed acquisition/mapping
refusals and 11 protocol refusals (including a cross-session substitution
and cancellation after readiness). The 12 numeric tests are separate
assessor controls: they do not dispatch additional scripts. The output
preserves original slot indices, including the withheld descriptor; the
two start ranks need not be identical when A skipped the candidate.

The fixed synthetic parser checks are deliberately smaller than the
[proposed public experiment](../../../docs/isolated-eligibility-pair.md).
There is no public-origin authorization in this experiment and no way to
substitute site responses for signed fixtures. Still needed for any
separately reviewed experiment: independent per-span **actual** parser,
final URL and layered CSP eligibility with genuine nonce and SRI checks;
one bounded ordinary receipt for each eligible unique resource with raw
MIME/charset, TLS, framing/redirect and lifetime validation; one-use
origin-bound grants with cumulative accounting; and proof on the sealed
realistic collector before any authorization decision. The existing entry
error diagnosis is unresolved. A positive synthetic trace is never a
successful search, rendered player, media decode or playback milestone.
