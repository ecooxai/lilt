# Computed style and inline declarations · local comparison

This is a small selected compatibility sample, not wptrunner or a full CSSOM
pass rate. It uses 24 complete files at
[WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/css/cssom).
The loader downloads missing pinned test data only and checks SHA-256. Source
bytes were checked against their Git blob IDs on selection. All browser runs
use local files and private configurations, 800×600 CSS px, device scale 1.

- 27 upstream declaration tests: indexed properties and iteration, inline
  declaration mutations, cssText, !important, assignments and invalid values,
  mutability, null/undefined and color serialization.
- 35 upstream getComputedStyle tests: defaults, display:none, !important,
  line height, live objects, attribute/element mutations, a root variable,
  stylesheet changes, visibility inheritance and override.
- 15 separate project diagnostics in local.html, including same-turn readback.
  Not part of either upstream denominator.

The named sample was frozen before running Lilt. It favors small standalone
synchronous HTML with no helper dependencies beyond the harness, and covers
unsupported subsets including CSS rule mutation. It does not sample large
generated property sweeps, constructable stylesheets, external resources,
asynchronous tests, nested browsing contexts or visual reftests.

## Reproduction

From the project root with sufficient resource headroom:

```sh
for engine in v8 quickjs; do
  env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-style/run.py --jobs 4 --engine "$engine" --binary build/lilt
done
```

Keep lilt-js, lilt-js-v8, lilt-js-v8.required, lilt-markup and lilt-raster
beside the CLI. Both hashes and actual engine selection are recorded.
tests/monitor.py records CPU, memory, disk and warnings per batch, not a speed
comparison. Short batches may finish between memory samples.

## Reading results

Chrome runs the original upstream testharness with a completion hook, then a
reporting adapter with the same original test predicates used by both Lilt
workers. Single unnamed tests default to the document title. Only harness and
reporting plumbing are changed, not test bodies, styles or expected values.
Chrome test count, ordered name digest and statuses must agree. Registration
mismatch (including dynamic names), script failure, missing API or timeout
cannot silently earn a pass.

P/F mark normal return/assertion failure; T/R/E mark type/reference/other
exceptions; U indicates missing or unmatched registration. Digits count
assertions reached. Strict requires a positive assertion count matching a
Chrome pass, plus the specified positive capability guards in manifest.json.
No-throw rows, if any, do not qualify. This does not verify actual painted
pixels, general CSS layout, delayed GUI style refresh or live website support.

## Recorded outcomes

- Chrome 156.0.8078.47: 62/62 upstream, 15/15 project controls.
- CLI 8dede1d0 at 8d6750d ([V8](results/51651d70.json), [QuickJS](results/f6afd9a6.json)):
  8/62 upstream (8/27 declaration and 0/35 computed); 16 failed assertions,
  38 unsupported. Project controls: 4/15. No resource flags. Artifact deltas
  include activity from other builds in the same project.
- CLI 0f8fb8d7 ([V8](results/171b61fd.json), [QuickJS](results/244df103.json)):
  29/62 matched the Chrome assertions and capability guards (10/27 declaration,
  19/35 computed); 28 assertion failures, 5 TypeErrors classified unsupported.
  Project controls: 14/15; the same-turn live visibility check failed. All five
  guards passed. No resource flags. No newly failing baseline passes.
- Audit caution: indexed-properties row 4, mutations row 5, and
  style-element-updates row 4 return the empty or initial value even though
  predecessor rows failed to establish a nonempty index or changed value.
  These three matches alone cannot demonstrate working invalidation or indexed
  access. Withholding all three leaves 26/62, not proof of full CSS support.

- CLI 7e2a763e ([V8](results/1ccf933a.json) and [QuickJS](results/299fecef.json)):
  46/62 directly asserted matches (both workers). Inline declaration
  enumeration, shorthand priority, color and IDL forwarding are supported.
  The current baseline is an initial projection, not yet synchronous
  style invalidation. Do not count same-value reset checks independently
  of predecessor failures as proof of a complete update path.

Historical snapshots through the 46-pass run predate removal of one extra trailing blank line from the project-only local.html and runner. Their recorded local file digests remain unchanged. No upstream source or test body was edited.

- CLI 7e2a763e ([V8](results/c92691ad.json) and [QuickJS](results/ed6d10ee.json)):
  61/62 directly asserted matches (both workers). The only remaining
  mismatch is the .sheet.cssRules[0].style mutation case. The isolated
  synchronous local read-through uses a small property and selector subset;
  it does not synchronously reflow geometry, import external stylesheets,
  or establish complete modern CSS support. All 15 separate controls pass.
