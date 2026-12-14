# URLSearchParams: synchronous Window diagnostic

The 11 [upstream WPT URL scripts](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/url)
listed in `manifest.json` were inspected and pinned at the same revision as
the DOM checks. All 98 registered subtests remain in the denominator:
append (4), constructor (32), delete (8), forEach/iteration (8), get (2),
getAll (2), has (4), set (2), size (4), sort (17), stringifier (15).
No outcomes used for selection. The 73 standalone subtests are reported
separately from 22 that need URL/searchParams coupling, plus one each that
also depend on DOMException, FormData and TextEncoder. These descriptive
categories are not pass rules.

## Reproduce

On Linux with /usr/bin/python3, psutil, Node, curl and Chrome for Testing:

```sh
/usr/bin/python3 tools/wpt-query/run.py --jobs 6
```

Run from the project root. Use `--binary /path/to/lilt` to test a frozen
pair with its matching `lilt-js` worker alongside it. Inputs live under
ignored `.work`; SHA-256 checks are required. Each comparison writes
a fresh output directory, printed on startup. The harness verifies the
browser and worker did not change during the run. Only trusted, vetted
local inputs are appropriate.

## What is measured

* Both engines execute each complete, unchanged .any.js script body inside a
  local HTML document. This tests Window-style execution only, **not**
  workers, cross-browser automation parity, Web IDL conformance generally
  or a wptrunner run. No test URL is navigated and no remote JS is enabled.
* Chrome first runs the complete pinned testharness.js with a completion
  collector, then the same lightweight HTML/inline adapter as Lilt. The
  adapter and driver are shared with `../wpt-dom`. Assertion predicates
  come verbatim from upstream; registration, assertion counting and title
  transport are custom. No tested API or expectation is polyfilled. The
  run aborts on differences in ordered name digest, case counts or outcomes
  between the two Chrome harnesses. Separate synthetic controls validate
  both positive and negative cases, missing APIs and empty checks.
* Lilt runs the actual CLI with `--enable-local-scripts --dump` in a pool of
  4–8 jobs. P = returned normally; F = assertion failure; R, T, E = reference,
  type or other error; U = incomplete transport. The suffix counts assertions.
  Errors and missing output count as unsupported (possibly engine bugs).
  The strict pass count requires a normal return with the same **positive**
  assertion count as a passing Chrome case. Raw returns are shown separately.
  A mismatch in count or a zero-assertion return is inconclusive.
* In this environment Chrome 156.0.8078.47 passed 96/98 raw. Both runs failed
  the two opaque-URL trailing-space mutation checks. The empty iteration test
  is valid upstream but calls no assertions on success (only assert_unreached
  on failure), so it is counted only for raw results. This leaves 95 Chrome
  positive-assertion passes; the strict overlap cannot exceed 95.
* The driver calls `tests/monitor.py` separately for Chrome and the Lilt pool.
  Per-run summaries include CPU, sampled PSS, individual max RSS, disk free,
  writes, project artifact growth and resource flags. Host disk and artifacts
  are shared; snapshots can miss short processes and are not RAM peaks.
  Reported wall time is diagnostic, **not** comparable performance: Chrome
  executes two harnesses in one isolated session, Lilt many parallel processes.


## Baseline

5986f387 / b0df1d87: **0/98**, all R0 (unavailable APIs). No resource
flags; Chrome capture 1.176 s, Lilt 0.181 s, 6 jobs. See
`results/b0df1d87.json` for the complete record.

## Recorded snapshots

* Worker `b0df1d87` lacked both URL APIs: 0/98 strict passes, 98 unsupported.
* Worker `ca949bb0` with CLI `68af482b` reached **71/73** standalone
  (Chrome 73), **71/98** overall. Three assertion failures: two unpaired
  surrogate conversions and one DOMException argument. The remaining 24
  cases reported missing APIs: URL-linked (22), FormData and TextEncoder.
  Both runs used six Lilt jobs. See `results/` for engine hashes, case
  outcomes and monitoring summaries. No whole-suite inference is intended.
* Worker `ecd9ff18` with CLI `f42794cc` reached **73/73 standalone**
  and **95/98 strictly confirmed** across these eleven files. All 98
  returned normally under the Lilt adapter. Three are inconclusive:
  two opaque URL cases that Chrome 156 failed and one empty iteration
  with zero positive assertions in both engines. The original Chrome
  harness passed 96/98 raw; 95 had positive assertions. This is not a
  whole-suite pass rate or independent engine certification. Six jobs,
  0.182 s Lilt and 1.226 s Chrome captures; no monitoring alerts.
  See [captured report](results/ecd9ff18.json).
