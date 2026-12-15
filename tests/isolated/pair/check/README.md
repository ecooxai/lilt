# Integrated, offline admission and original slot observations

This Linux test combines the [disconnected two-arm barrier](../README.md)
with a stricter, separately signed input set and the existing read-only
QuickJS observer. It is **not** an HTTP client or a public-site test.
The only origin in accepted packets is the reserved `https://lilt.invalid`.
No URL, response file or input switch is accepted. All source and field
bytes in the cohort were generated for this test. No viewer, site
credentials, physical device or media is involved.

## Reproduce

From the primary repository, with its existing pinned dependencies,
bubblewrap and libsodium as described for the parent test, use fresh
monitor labels, verify completion and resource flags after each command:

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
export CARGO_NET_OFFLINE=true
/usr/bin/python3 tests/monitor.py check-build make -s -j1 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/pair/build.mk -f tests/isolated/flow.mk -f tests/isolated/pair/check/build.mk checked-pair
/usr/bin/python3 tests/monitor.py check-pair /usr/bin/python3 -B -O tests/isolated/pair/check/probe.py
```

The output is `tmp/admit-report.json`. The generated fixture verifier is
unique per fresh key build. The source set, input digest and script
ordinals are fixed. All 144 signed packets are small, synthetic records;
signing negative controls does not turn them into permitted responses.

## What changes, and what does not

Both arms have seven original parser slots, including **two inline
scripts** (1, 4), **one JSON data block** (2), and **four external
classic declarations** (3, 5, 6, 7). The HTML, original attributes,
common source bodies, response metadata, status and policy are
identical in the positive pairs. No inline nonce is exposed to JavaScript.
Neither arm executes the JSON. Only the fifth slot differs in permission:
the restricted A renders its metadata in the DOM, without any source or
grant. The synthetic B gets the validated non-`.js` candidate. The
original src is not renamed in either. The nonce and SRI are validated
before a program can be staged. B can also be refused; A cannot execute
on its own when this happens.

- A separate strict pass over the authored raw tag sequence must match
  every parsed node's position, opening extent, parent, attributes,
  inline span and phase. It rejects ambiguous forms, extra slots,
  templates, base changes and alternate origins. This deliberately models
  one bounded test-document shape, not arbitrary HTML.
- `prepare.py` checks pinned dependencies and extracts the **unchanged**
  normal `entry_policy` from `page.c`. `admit.h` calls that code and the
  original `static.h:entry_source`. Independently it checks each
  applicable list in two response policies and an earlier meta policy;
  a strict parser script needs a matching nonce and a self host is never
  permission to run inline. Preflight requires exactly one ordinary
  OMIT_EXT and matching normal decisions for every other external.
  The test does not change the real catalog or the real loader.
- The generated raw field snapshots require an unambiguous Content-Type
  and Content-Length. They reject unsupported charset, transformations,
  duplicate fields and transfer ambiguity. The document has two
  explicit CSP fields. External grants require a one-to-one match and
  status 200, strict JS MIME, validated UTF-8 and any declared SRI
  against the body, including a strongest-algorithm check. All original
  slots are checked before consuming the first script response.
- Only after both PREPARED receipts and the common-map checks does the
  parent issue two private GO records. Neither VM can fetch. The original
  observer owns two pipes and receives no display or device permissions.
  The 32 KiB per-packet bound, 2.4 s parent deadline and complete
  teardown checks of the barrier are unchanged.

## Reading the result

The original slot is the parser index, **not** the counter of starts.
The example consumer in slot 7 first starts **fifth** in A, **sixth** in
B, and is still correctly identified when a defer changes the order.
It can actually fail on a missing indexed Window property via a local
variable before a `.prototype` access. The pinned interpreter reports
that bounded transition directly; the active slot is captured before
error formatting. In this checked target, classification never searches
an exception string. A different receiver, deliberate lookalike message,
getter, present-undefined property or an earlier caught exception cannot
stand in for that transition. The VM hook is intentionally limited to
the tested path and does not identify a key, a writer or a website API.
There is no key export, host lookup, second property read or content log.

Per successful result the 36 unsigned fields are a fixed prefix
(magic, role, fixture, slots, starts, faults, ambiguous, DOM marker)
and seven quartets (phase, actual start, terminal, family). Phase 4 is
JSON state; terminal 3 is inert. Family 1 means the observed local
missing-index transition in this target. Family 2 is any other failure.
The independent fixture oracle checks each quartet after the host has
selected the first attributable consumer from A alone. The DOM marker
checks the original order, currentScript, visibility of preceding data
and the final read effect, not a rendered frame.

The 19 positive pairing scenarios include both repairs and unrelated
faults. Of these, four are consistent with an earlier dependency, one
too late, one unrepaired and thirteen inconclusive. These categories
are not scores. An unrelated prefix fault, failed provider, ambiguous
async order or absent observation overrides the repair signal.

The 53 negatives must stop at their exact pre-dispatch checkpoint:

| Exit | Gate | Cases |
|---|---|---:|
| 11 | Top-level raw fields | 4 |
| 12 | Document shape | 2 |
| 13 | Source spans | 5 |
| 14 | Independent policy intersection | 8 |
| 15 | Sole contrast and unchanged decisions | 4 |
| 16 | Script role, URL and origin | 10 |
| 17 | Asset and response binding | 6 |
| 18 | Raw asset fields and framing | 11 |
| 19 | UTF-8 and SRI | 3 |

Every refusal requires zero released arms, zero guest result data and
full teardown. These are diagnostic exit codes on pinned fixtures only.
Malformed envelopes and common-map/transport failures are exercised by
the separate parent suite, not added to these counts.

## Remaining boundary, not an authorization

This cohort has only seven slots under 32 KiB. Its fixed shape, two
canonical response policies, strict field syntax and known JSON state
are **not** a general web parser or a trust boundary for other input.
A useful one-document comparison would require independent full mapping
and exact response checks for the actual accepted HTML/CSP and larger
bounded slot counts, plus a separate approved broker binding that
one immutable nomination to a single ordinary anonymous acquisition
under the existing aggregate budget. No replay or viewer is present.
Review that handoff independently first. Stop on unsupported policy,
unknown provenance or a missing unique candidate; do not weaken the
ordinary restrictions. A repaired synthetic read is not proof of the
cause of a live failure or of usable search, rendering or playback.
