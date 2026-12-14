# Geometry and synchronous observer API comparison

These are **selected local fixtures, not wptrunner**. Eight original HTML tests from
[WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8)
are pinned in manifest.json. Setup checks SHA-256 of the cached test inputs, fetching
only missing static test inputs from that revision. The original inputs were also
checked against their Git blob IDs. The browsers load local files, not live sites.

## Scope and counts

- 40 DOMRect and DOMRectReadOnly subtests: DOMRect-002 (32)
  and DOMRect-nan (8). DOMRect-001 covers the same 30 constructors and
  property cases as -002 without the two fromRect cases, so is not counted twice.
- 5 DOMRectList interface / indexed and item() getter tests on one ordinary block.
- 33 IntersectionObserver tests for option getters, exceptions, frozen thresholds
  and absolute unit normalization for rootMargin and scrollMargin.
- 1 ResizeObserver invalid observation target test. Its TypeError alone cannot
  establish successful valid observation, so independent positive guards require
  construction, observing a real element and disconnecting.
- 8 additional project-owned controls (local.html), scored separately from
  the 79 upstream cases. A private project-only Chrome options readout, where
  supplied, is descriptive only.

No timers, callback delivery, observer geometry/visibility changes, subframes,
DOMMatrix, DOMPoint, DOMQuad or public scripts. These tests do not demonstrate
layout or rendering parity. No file is selected based on the observed Lilt result.

## Method

Run from the repository root on a quiet host:

```sh
for engine in v8 quickjs; do
  env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-geometry/run.py --jobs 4 --engine "$engine" --binary build/lilt
done
```

Keep lilt-js, lilt-js-v8, lilt-js-v8.required, lilt-markup and lilt-raster
beside the CLI. Each report records exact binary digests, chosen worker and
Chrome version. Resource monitoring is separate per browser batch; short
samples may understate peak memory. Do not compare browser speeds here.

The same selected HTML runs under the upstream testharness in Chrome and
with an inline reporting adapter on Chrome and both Lilt workers (private
profiles, local scripts, 800×600 CSS px). The adapter uses original upstream
assertion predicates and synchronous setup callbacks. It changes no test
bodies or expected values. Chrome registration counts, ordered name digest
and result statuses must agree; missing registrations, missing API, script
error and timeouts are unsupported, not passes. This is a same-turn API
comparison only.

P/F = normal return/assertion failure, T/R/E = type/reference/other exception,
U = unsupported or missing registration; digits count assertions reached.
Strict passes require a positive assertion count matching a passing Chrome
case and applicable capability guards. An observer setup test registering
nested tests has no direct assertion (P0); its nested tests count separately.
No-assertion rows and unsupported positive controls cannot earn strict credit.

## Recorded outcomes

Chrome 156.0.8078.47 returned normally on all 79 upstream cases, of which
78 asserted a result. The observer-attributes registration wrapper is P0.

- CLI d163135f ([V8](results/b23ed2dc.json) and [QuickJS](results/aa3f8670.json)):
  0/79 raw, 69 unsupported and 10 failed assertions.
- CLI a8d2f39b ([V8](results/a90c8eeb.json) and [QuickJS](results/e3537c8b.json)):
  62/79 raw, 61 strict, one shared P0, 11 failures, 6 unsupported. Four
  NaN width/height edge serializations and seven scrollMargin comparisons
  failed; six non-pixel absolute rootMargin units were unsupported.
- Out-of-WPT controls on a8d2f39b: 7 strict, one inconclusive. Control 6
  expects exact decimal threshold values. [Separate Chrome readout](results/native-margin.json)
  for [the fixture](native-margin.html) returned float-rounded values for
  0.1, 0.2 and 0.6 while Lilt preserved double precision. No pass is awarded
  in the paired comparison for that difference.

- CLI 8dede1d0 ([V8](results/51651d70.json) and [QuickJS](results/f6afd9a6.json)):
  79/79 normal returns, 78 directly asserted matches and one shared P0.
  Absolute CSS length and percentage parsing, scroll-margin expansion and
  NaN geometry were corrected. This synchronous cohort does not test
  observer timing or actual paint. See tests/geometry_gui.c for GTK
  threshold crossing, scroll, resize and navigation coverage.

The archived project-only control HTML included one extra final blank line
that was removed during source cleanup; its hash differs from later runs.
No upstream fixtures or assertions were changed.
