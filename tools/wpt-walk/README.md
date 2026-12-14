# TreeWalker, NodeIterator and NodeFilter · selected local comparison

**Not wptrunner.** 61 synchronous Window subtests across 15 HTML sources
at [WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/dom/traversal).
The HTML sources, two upstream support scripts and testharness.js are pinned
by SHA-256. Missing fixtures are downloaded at setup only; both browsers read
local files. From the Lilt project root:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-walk/run.py --jobs 4 --binary build/lilt
```

Keep the matching lilt-js adjacent to lilt. Use a private copy when builds are
changing. The runner checks both hashes before and after and uses separate
tests/monitor.py records for Chrome and Lilt. A short batch can finish between
samples; timing includes harness overhead and is not a speed or memory benchmark.

## Scope

- All single-realm HTML files from the pinned top-level dom/traversal directory
  plus dom/nodes/Document-createTreeWalker.html. Excludes cross-realm / frame
  cases, non-HTML files and unfinished tests. Twelve files are complete.
- Three excerpts omit the external common.js and the generated, eval-based
  long-running matrices that depend on it. NodeIterator.html retains six
  defaults, exception and recursion cases; NodeIterator-removal.html keeps two
  independent targeted pre-removal cases; TreeWalker.html keeps its recursion
  test. Inclusive 1-based line numbers are in manifest.json; [] = complete.
- Original test bodies, assertions, and names are unchanged. The runner
  embeds the upstream assert-node.js and constants.js helpers at their script
  locations. They are not browser API implementations.

## Audit

Chrome runs the pinned upstream testharness.js with a completion collector.
Both Chrome and Lilt also run the wpt-stream lightweight adapter, augmented
with synchronous setup and cleanup, read-only checks and DOM exception
assertions. Predicates are taken from the same upstream harness. Lilt runs
the local script CLI, not a GUI browsing context. Chrome case count, ordered
name digest and status must agree with the full harness in each file. Missing
or incomplete Lilt registration is uncredited for the affected file.

P/F = return/assertion failure; R/T/E = reference/type/other error, U =
missing/incomplete result. Digits count explicit assertions reached.
Strict matches require an actual Chrome pass and identical positive assertion
counts, plus the applicable positive control for negative/empty outcomes.
Five independent traversal/filter controls and separate adapter controls for
failed, absent, vacuous, and promise results do not count as WPT cases.
A no-assertion return (P0) and a Lilt pass when Chrome fails are inconclusive
for the strict cross-engine score, not Lilt assertion failures.

## Runs

- CLI a0bca888 + helper bb4a0620: both engines 59/61 raw. 57 strict positive
  matches; 58 positively asserted Chrome passes. Both returned from detach()
  without assertions. Lilt alone failed removing an accepted node inside its
  filter (during #1, F5 vs P7); Chrome 156.0.8078.47 alone failed the no-successor
  pre-removal case (remove #2, P6 Lilt vs F5 Chrome). Both failed backward
  traversal when a filter removes the final branch (during #4, F4).
  All five independent traversal controls passed. See results/bb4a0620.json.

- CLI a0bca888 + helper 7aa315ed: **61/61 vs 59/61 raw**. Of those,
  58 were matching positive-assertion returns, one was a shared P0,
  two passed in Lilt only (removal inside a filter, backward traversal
  without a successor; ordinary pre-removal without a successor).
  Neither Chrome-only nor joint failures, no timeout. This is a small
  synchronous sample, not an overall compatibility or speed comparison.
  See [results/7aa315ed.json](results/7aa315ed.json).
