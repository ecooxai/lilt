# Typed markup: disconnected compatibility gate

This target is a **controlled QuickJS fixture**, not a browser preference.
It accepts a finite ordinal selected from `samples.py`, not a URL, new policy
or arbitrary script. There is no loader, persistent profile, media path or UI.
The only scripts are independently authored tests hashed at build time.

## Why this is separate from the browser

The existing HTTPS client in `src/net.c` collects the enforced
Content-Security-Policy values. `policy_add` in `src/policy.c` intersects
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
