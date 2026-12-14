# MutationObserver · pinned local WPT sample

**Not wptrunner or a whole-suite pass rate.** Nine upstream files, 65 Window
subtests; the runner loads local HTML only. Fixtures are pinned to WPT
[9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/dom/nodes)
with exact SHA-256s and 1-based inclusive source ranges in manifest.json.
Sources were checked at selection time against upstream Git blob IDs. The first
run downloads missing pinned material from the official WPT repository into
ignored .work; no site scripts, live pages, or account data are used.

From the project root, with the standard test dependencies present:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-mutation/run.py --jobs 4 --binary build/lilt
```

Keep the sibling lilt-js worker with the CLI. Both are hashed before and after.
For a changing build, copy both to the same private snapshot folder and use its
lilt path instead. The run prints a scratch directory with report.json, pages,
individual observations, and diagnostics. The two browser launches are monitored
separately using tests/monitor.py. Sampling can miss a short-lived process;
the timing and memory records are diagnostics, not a performance comparison.

## Scope and audit

- Included whole files for option sanity, overlapping registrations, callback
  arguments, disconnect, and takeRecords; all ten synchronous tests in transient
  registrations; the first ten runMutationTest declarations, in source order,
  from each of attributes, childList and characterData. Original markup and
  support code are retained for those excerpts. The window.js excerpt gets a
  Window HTML shell. The original mutationobservers.js is inlined where used.
  No clocks, later tasks, cross-realm, parser-interleaving or worker scenarios.
- Chrome runs the pinned upstream testharness.js with only result collection
  substituted, then the same cases through a lightweight adapter. Lilt runs
  this same adapter with --enable-local-scripts --dump on file:// pages.
  Original assertion predicates are extracted verbatim. No DOM helpers or
  observer polyfills. Disagreement on Chrome outcomes, names or counts fails
  the comparison. Lilt incomplete registration or different name hash
  withholds credit for the entire affected page.
- Synchronous test and same-turn async_test callbacks only. An observer test
  must signal done; the collector gives two Promise checkpoints before marking
  unfinished callbacks unsupported. No substitutions for setTimeout.
  Missing callbacks, assertion failures, successful callbacks, deliberately
  missing APIs and zero checks have separate out-of-denominator controls.
- Adapter codes P/F = return/assertion failure, R/T/E = reference/type/other
  error, U = incomplete or unusable. Digits count explicit assertions.
  Strict credit requires a Chrome pass with matching positive assertion count.
  Raw P0 no-throw cases are kept in the total, but withheld as inconclusive.
  Four negative option tests additionally require successful registration and
  positive attribute/child record controls. Empty transient disconnect results
  require a positive transient record control, and the empty second drain requires
  the matching nonempty first drain. Five extra observer guards are not WPT.
- Check the ordered names and per-case codes before trusting any percentage.
  One upstream sanity description names attributeFilter when the body actually
  supplies attributes: ["abc"]. Kept as written; not evidence for filtering.

## Recorded runs

- Baseline CLI 36783721 + helper 3874094d: 0/65 raw; 65 unsupported.
  Chrome 156.0.8078.47 returned 65/65 with 53 directly asserted and 12 P0.
  On the baseline, childList stopped after six of ten registrations; the
  entire group was marked unsupported. No monitor flags.
- Candidate CLI 36783721 + helper 210cf01a: 64/65 raw vs 65/65 Chrome.
  52/53 directly asserted passed; 12 P0 inconclusive, one failure, no unsupported.
  Five auxiliary observer guards passed. The sole failure was attribute case 6:
  changing HTMLInputElement.type then id did not yield the expected record count.
