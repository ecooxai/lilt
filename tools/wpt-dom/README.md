# Synchronous DOM checks from WPT

This is a local diagnostic, **not wptrunner and not an overall Web Platform
Tests pass rate**. The manifest identifies 31 manually reviewed, synchronous
DOM HTML tests (123 named subtests) at the same [upstream WPT revision](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/dom)
as the CSS checks. Files cover event construction, propagation and listener
ordering, DOMTokenList, ordinary/namespaced attributes, closest and query
selectors. They are **not a randomized sample**; e.g. one closest file alone
contributes 29 subtests. Scope excludes async/promise tests, navigation,
manual input, security/fuzz/reproduction cases, cross-frame work and external
helpers. Unsupported subtests still count toward the denominator.

## Run

From the repo root on Linux with Node, Chrome for Testing, Python 3/psutil,
curl, and matching adjacent `build/lilt` and `build/lilt-js`:

```sh
/usr/bin/python3 tools/wpt-dom/run.py --jobs 8
```

Pass `--binary /absolute/path/to/lilt` to use a stable pair elsewhere;
`--report my-report.json` writes a chosen report outside the scratch run.
The runner verifies raw source and full testharness.js hashes, caching originals
under ignored `.work/raw/`. Generated local HTML, isolated Chrome profile and
CLI dumps remain in separate ignored run directories. No physical input or
remote JS, installed browser profiles, extra privileges or renderer imports.
Use only a trusted/verified manifest: the reviewed local test bodies run as JS.

## How to interpret

* First Chrome runs the ordinary test bodies with **complete upstream
  testharness.js**, locally resolving its source and replacing only
  testharnessreport.js with an add_completion_callback collector.
* Both Chrome and Lilt then run the **same adapted local HTML**. The inline
  adapter replaces testharness.js and removes its external UI reporter;
  the original inline test bodies and markup are not rewritten. The 11
  predicate/helper functions are taken verbatim from verified testharness.js.
  The adapter implements synchronous registration, setup, listener steps,
  cleanup, counting and compact reporting, not full harness lifecycle,
  error formatting or timeouts. It does not add DOM APIs. Chrome compares
  its two runs by ordered test name digest, count, assertion presence and
  pass/fail. Any disagreement aborts the measurement. A separate synthetic
  control checks equality, inequality, bad assertions, missing methods and
  zero-assertion reporting, excluded from scores.
* Chrome uses a private headless CPU process and local files. Lilt runs once
  per adapted file with `--dump --enable-local-scripts`, which must record
  script execution and the final title marker. Missing or malformed reports
  and mismatched test-name digests count as unsupported; never as passes.
  The eight-hex-digit-or-shorter digest is FNV-1a over each name's UTF-16
  code units followed by a null, in order. Original file SHA-256s, not this
  compact transport check, pin the actual bodies.
* Raw statuses: P returned, F threw AssertionError, T TypeError, R
  ReferenceError, E other exception, U missing report. The number counts
  calls to public assertion functions. **Strict pass** requires a nonzero
  count equal to a passing Chrome case, not just lack of exceptions. F is a
  failure; T/R/E/U are conservatively unsupported (may also reflect engine
  bugs). If the test returned but counts differ or Chrome itself failed,
  it is inconclusive, not credited as a pass. For this snapshot Chromium
  failed AT_TARGET order on plain EventTarget, Window and MessagePort in
  both modes. Check individual statuses rather than assuming parity.
* Measurements are diagnostic duration only: Chrome runs twice per page
  serially, Lilt once in a bounded process pool. Process-tree summed RSS
  may count shared pages multiple times. One-second host CPU samples include
  unrelated load. Do not use these numbers to compare browser speed or RAM;
  see the separate static performance report.


## Frozen Linux checkpoint

See `results/f153c115-ad87fc52.json`. Linux C CLI f153c115 + interpreter
worker ad87fc52: **42/123** strict shared passes (34.1%), 25 assertion
failures, 54 unsupported, 2 inconclusive. Chrome for Testing
156.0.8078.47: **120/123** (97.6%) in both modes. Of those 120 Chrome
passes, Lilt met 42 (35.0%). Breakdown: events 25/40 vs 37/40, token list
14/14 vs 14/14, attributes 1/8 vs 8/8, selectors 2/61 vs 61/61.
Lilt's two additional AT_TARGET returns on EventTarget and Window are not
counted. Earlier outcomes are preserved in `results/progression.json`.

## Scoped selectors and attribute maps

[6a3b039ec6.json](results/6a3b039ec6.json): Lilt CLI c9303e13 and worker
6a3b039e, **108/123** strict shared passes, 13 unsupported, 2 inconclusive;
Chrome 120/123. Selectors 61/61, attributes 8/8, tokens 14/14, events 25/40.
This is the same bounded synchronous cohort, not the full DOM suite.
