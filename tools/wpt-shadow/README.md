# Shadow DOM and slot assignment · selected local checks

**Not wptrunner.** 42 synchronous Window cases selected from seven files
at [WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/shadow-dom).
All original test bodies, names and assertions are preserved. The manifest
records SHA-256 and inclusive 1-based line ranges ([] = whole file). Source
bytes were checked against Git blob IDs at selection time. Initial setup
downloads missing input files only; both browsers run file-only pages.
Run from the project root on Linux:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-shadow/run.py --jobs 4 --binary build/lilt
```

Keep matching lilt-js adjacent to lilt. Both executable hashes are checked
before and after. Use a private frozen copy when builds are changing.
Chrome and Lilt batch launches use separate tests/monitor.py records. Timings
include harness overhead, and short runs can fall between memory samples.
Not a performance benchmark.

## Scope and limitations

- Entire HTMLSlotElement-interface, Slottable-mixin,
  Element-interface-shadowRoot-attribute and slots-outside-shadow-dom files.
  HTMLSlotElement passes the nonstandard dictionary key `flattened` in some
  tests. These are **not** evidence of flattening; only the tests actually
  using `flatten: true` exercise that option.
- Element-interface-attachShadow first four tests (without the unused common
  helper); ShadowRoot-interface class, constructor, host and innerHTML;
  shadow-root-clonable programmatic cases and declarative parser case.
  The sample excludes focus, stylesheet lists, duplicate/disallowed host
  matrices, dynamic declarative insertion and event timing.
- Separate **project-only** local.html: 12 parser, tree scope, connection,
  assignedElements, fallback and nested slot checks, including open and
  closed roots. They are not WPT and excluded from overall. This runner
  compares DOM behavior, not rendering or style isolation.

## Audit

Chrome runs these cases using the pinned upstream testharness.js with a
completion collector, then both browsers run the original predicates via
the lightweight local wpt-stream adapter. Lilt uses local scripts and dump
output. Chrome name/count/status mismatches invalidate the comparison.
Incomplete registration or name hash mismatch in Lilt withholds credit for
the affected page. P/F = return/assertion failure; R/T/E = reference/type/
other error; U = incomplete. Digits count explicit assertions. Strict matches
require the same positive assertion count and a Chrome pass. Five additional
guards show actual open/closed roots and successful node distribution.
TypeError alone does not demonstrate a present API; selected negative and
empty-result tests require positive guard evidence. Separate controls for
assertion failure, missing API, and Promise outcomes are not WPT cases.

## Recorded runs

- Baseline CLI cd54f203 + worker 39c95567: 1/42 raw, 0/42 strict; 32
  unsupported, nine assertion failures and one inconclusive result. A
  missing attachShadow also throws TypeError; all five positive guards
  failed. Project checks 0/12. Chrome 156.0.8078.47: 42/42 WPT with
  positive counts, 12/12 project checks.

- Candidate CLI 518c7f2c + worker c7ca6d5a: 42/42 returned and strict,
  all 12/12 independent project checks. Same pinned sources and comparator.
  The earlier development worker 865a8988 returned 42/42 strict too but
  only 11/12 independent checks: mixed light text was packed ahead of a
  named slot sibling. It was not promoted. The projection now preserves
  sibling order and reorders all children of a touched slot.
- The project's separate tests/shadow.py suite checks dispatch retargeting,
  cancellation of a slot's fallback, mixed-text normalization and five
  rendered color layouts, including assignments, fallback and suppression.
  This does not certify style-sheet encapsulation, focus behavior, browser
  public script execution or playback of a live site.
