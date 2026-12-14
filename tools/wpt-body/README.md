# Response and Body: local Window diagnostic

Six small [official WPT files](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/fetch/api/response)
run with their complete script bodies in local HTML. All 69 registered
subtests count: defaults and status (9), Content-Type (18), invalid
initialization (10), static error (2), static JSON (16), consumption of
empty bodies (14). No network fixtures, detached/shared memory, external
test utilities, long streams, stress cases or worker contexts. This subset
does not cover actual HTTP fetch, cloning or the entire Fetch Standard.

## Run

From the project root on Linux with /usr/bin/python3, psutil, curl, Node
and Chrome for Testing:

```sh
/usr/bin/python3 tools/wpt-body/run.py --jobs 6
```

To test a frozen pair, add `--binary /path/to/lilt` and leave the matching
`lilt-js` alongside it. The driver checks both executable hashes before
and after. Test sources and testharness.js are pinned by revision and
SHA-256. Each run prints its own directory under ignored `.work/`.
Use only vetted, local inputs.

## What the numbers mean

Chrome runs both the full unmodified testharness.js with a result collector
and the local inline adapter used by Lilt. Their status, number of cases,
ordered name digest and pass/fail outcomes must agree. The collector waits
for the adapter's completion promise, not the possibly earlier load event.
The local adapter imports predicate, promise rejection and name sanitizer
functions verbatim from the pinned harness. Registration, serialized execution
of promise tests, counts and title transport are custom. It implements only
what these scripts need and does not expose or replace any API under test.
Lilt runs its own CLI with `--enable-local-scripts --dump`. This is not an
official wptrunner run or an assessment of arbitrary remote scripts.

* P = normal return; F = assertion failure; R, T, E = reference, type or
  other error. U = incomplete registration or missing output; no case in
  that script gets credit. For example, response-consume-empty creates a
  Blob at top level: without Blob even the earlier registered checks are
  inconclusive and this report counts all 14 as unsupported.
* The suffix counts assertions. A strict pass requires the same positive
  count as a passing Chrome test. A mismatch, zero assertions or a return
  where Chrome failed is inconclusive. A valid constructor is required
  separately for the error checks. A working Response.json() round trip
  is required for that script, since an absent API can also throw TypeError.
  Eleven synthetic controls include positive, negative, absent, empty,
  fulfilled, rejected, wrong rejection and unexpected fulfillment cases.
  Controls and prerequisite guards are outside the denominator.
* Chrome 156.0.8078.47 passed 68/69 in both modes. “Consume empty FormData
  response body as text” failed at the assertion expecting zero characters;
  passing all 68 shared outcomes would not prove 69/69 standards conformance.
* Both batches run under `tests/monitor.py`. Reports record CPU, disk free,
  writes, shared artifact growth, sampled process-tree PSS and individual
  max RSS. A single sample cannot capture peaks during a subsecond test.
  Chrome runs two harnesses, while Lilt runs a parallel batch; do not
  compare these timings as browser performance.

## Snapshots

* CLI `1a19b57d` + worker `a166c98c` before Response: 0/69 strict, 16
  assertion failures, 53 unsupported. See `results/a166c98c.json`.
* CLI `1a19b57d` + worker `946ad1a5` with bounded Body types: 68/69 strict;
  only empty FormData as text fails in both engines. See `results/946ad1a5.json`.
