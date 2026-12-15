# Typed markup: disconnected compatibility gate

This target is a **controlled QuickJS fixture**, not a browser preference.
It accepts a finite ordinal selected from `samples.py`, not a URL, new policy
or arbitrary script. There is no loader, persistent profile, media path or UI.
The only scripts are independently authored tests hashed at build time.

## Why this is separate from the browser

The HTTPS client in `src/net.c` preserves individual enforced field
boundaries ([private HTTPS checks](../../policy_fields.md)). `policy_add` in `src/policy.c` intersects
recognized source lists (16 layers, 16 KiB). It ignores unrecognized
directives, including the Trusted Types directives. The ordinary browser
does not execute public scripts. Its generic source-list machinery is **not**
a Trusted Types implementation. The pre-existing disposable entry realm
denies HTML string sinks without a policy factory. That is a restriction,
not an implementation of per-document conversions.

The gated code runs only under `LILT_TYPED_FIXTURE` with the private,
one-shot, disconnected runtime. Preprocessing without that flag is
unchanged. Both the shipping browser and the previous one-shot runner keep
their old policy. No result identifies the cause of any site failure.

## Checks

- `src/program_plan.h`: reserve packed length plus one terminator for each
  source and inert state. An omitted external adds no bytes to the restricted
  projection. Check both extents before resource delivery; match declared
  lengths again when synthetic records arrive. The separate
  [projection test](../pair/nominate/README.md) exercises 4 MiB exactly,
  4 MiB + one, and mismatching metadata. A body of unknown size is not
  evidence of available capacity.
- `src/typed_policy.c`: consume separate enforced field values or a joined
  list. Parse all layers, preserve source-list restrictions, and reject
  unsupported/ambiguous syntax in this strict profile. Only a matching
  nonce can authorize the fixture's static inline script. Every applicable
  source list must independently allow it; the real document check applies
  again through `policy_inline`. A TT-only layer does not authorize a
  script. Any `require-trusted-types-for 'script'` requires typed HTML.
  Every `trusted-types` list must permit the exact case-sensitive name.
  Duplicate names must also be permitted by every list. The default policy
  is unique.
- `src/typed_html.h`: privately held wrapper identity and contents, callbacks,
  default conversion, correct sink names, and rejection before mutation.
  ShadowRoot and Element innerHTML and DOMParser HTML parsing use the same
  conversion step. The only permitted markup in this fixture is inert text
  with a few attribute-free formatting tags. A value brand is not a grant
  to load a URL, install a handler or execute code.
- The parent checks the identity, pipes, namespaces and limits before
  delivery. It transmits only the exact script of an approved size and
  verified policy, not a substitute on error. All successful returns must
  have a completed marker, expected DOM structure committed by the host,
  updated title, exactly one attempted program, and no uncaught fault.
  Every guest must cleanly exit, including refusals.
- `reference.py` checks the 33 portable controls on a separate clean
  headless Chrome profile with local file pages and equivalent CSP meta
  elements. It reuses the comparator pipe and checks the same outcome.
  The two Lilt-only inert ceiling and no-active-grant controls plus all
  pre-dispatch refusals are intentionally outside that comparison. These
  are custom cases, not official WPT, network tests or a throughput score.

## Limits

The grammar is intentionally small. No generalized CSP parsing, reporting,
active TrustedScript/TrustedScriptURL use, TT-enabled code generation, live
factory permissions, arbitrary templates, per-navigation profile transport,
or V8 implementation is claimed. Integrity pins are local regression
controls, not response provenance. Declared lengths and enforced values are
predeclared here; they have not been obtained from an actual public response.
The separate no-VM map still does not hand this runner any live data.
No trial should infer an exact directive, dependency, effective policy or
projected size from a prior aggregate.

## Reproduce from the root

Use a fresh monitor label for each execution. Stop for a nonzero exit or
resource flag. Use no visible display.

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
/usr/bin/python3 tests/monitor.py typed-build make -s -j2 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/typed/build.mk typed-controls
/usr/bin/python3 tests/monitor.py typed-probe /usr/bin/python3 -B -O tests/isolated/typed/probe.py
/usr/bin/python3 tests/monitor.py typed-reference /usr/bin/python3 -B -O tests/isolated/typed/reference.py
```

Numeric summaries live in `build/isolated/typed/report.json` and
`build/isolated/typed/reference.json`. Only the test names and decisions,
not script contents or actual policy values, belong in the evidence.

## Original-header handoff

`transfer.c` and `lesson.py` exercise a **single closed-world fixture** with four
ordered slots (bootstrap, inert JSON, external classic, consumer) and three
separate enforced field values. No real address or response can be supplied.
The original browser, public diagnostic, two-role comparison, and previous
50 isolated cases have no route to this target.

A local one-build signing key signs only a precommitted finite metadata set.
The key is then discarded. Its signatures bind each original document,
three boundary-preserving field values, predeclared body digest and length,
response metadata, ordinal map and URL. This is fixture integrity, **not**
TLS or evidence of a real origin. The trusted test process uses a fresh
non-networked guest and an absolute 2.4 s admission-through-exit deadline.

1. Before sending any external bytes, verify the signature, canonical
   statuses, MIME/length fields, exact synthetic target, each script's own
   nonce against each applicable layer, the source spans and parents, and a
   4 MiB packed size including JSON and terminators. Only a complete plan
   returned on that guest's verified pipe permits one asset write.
2. Verify its exact size and digest, prefer the strongest SRI, then compare
   each projected slot's byte count, kind, identity, order and parent to the
   admitted parsed tree. Only now can the guest start QuickJS.
3. The provider reads the preceding inert JSON, confirms its original resource metadata,
   rejects mutations through both property and attribute APIs, and creates a policy
   only when permitted. The consumer requires an unchanged DOM on a plain
   string write, then applies a typed value if creation was permitted.
   Both the script and host verify the outcome, including a committed title
   and completion marker and a changed span or unchanged original text.
4. Require complete numeric results and the whole process chain reaped,
   including signature, metadata, size, mapping and body refusals.

This is a one-use, single-arm QuickJS test. The supported grammar requires
three simple, canonical enforced fields and a nonce profile. It does not
implement general script authority, run blocked scripts, accept arbitrary
HTML, handle redirects, combine public snapshots or represent the broader
4 MiB size sample. Its responses describe a teaching document, not any real
site, and do not explain a prior site failure.

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
/usr/bin/python3 tests/monitor.py transfer-build make -s -j2 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/typed/build.mk -f tests/isolated/typed/transfer.mk typed-transfer
/usr/bin/python3 tests/monitor.py transfer-check /usr/bin/python3 -B -O tests/isolated/typed/transfer.py
```

Summary: `build/isolated/typed/transfer.json`. The test key is for this build
alone; regenerating it changes the executable digest.
