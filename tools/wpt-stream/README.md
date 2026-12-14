# ReadableStream: local default-reader and controller diagnostic

The [five pinned WPT sources](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/streams/readable-streams)
contain 84 registrations. The sample includes all **66** that are standalone
and timer-free: constructor (1), default-reader (29), count-queuing-strategy-
integration (4), general (26/39), cancel (6/11). The 18 exclusions are the
tests using delay, flushAsyncEvents, step_timeout or utility-based source
adapters. See `manifest.json` for exact one-based exclusion numbers,
revision and source SHA-256. No network, transfer, shared memory, BYOB,
worker, stress or security tests.

Each selected declaration and its file preamble are copied byte-for-byte
into an isolated local HTML document. Unused metadata dependencies are not
loaded. Isolation keeps a pending read from obscuring all later tests.
This is not the complete WPT suite, a forwarded .any.js file, a test of
inter-test interactions or a wptrunner conformance result.

## Reproduce

From the project root on Linux with /usr/bin/python3, psutil, Node, curl
and Chrome for Testing:

```sh
/usr/bin/python3 tools/wpt-stream/run.py --jobs 6
```

For a preserved pair add `--binary /path/to/lilt` and keep matching
`lilt-js` alongside. Binary hashes are captured and verified before and
after each run. Each invocation prints its own ignored `.work/` directory.
Use only vetted local inputs.

## Interpretation

Chrome runs the selected declarations both with unmodified testharness.js
and the lightweight inline adapter used on Lilt. Every registered name
digest, case count and outcome must agree. Original assertion and promise
rejection predicates are inserted verbatim from the pinned harness.
Registration and reporting are custom; no API being tested is polyfilled.
The collector waits for a completion promise, not just page load. Lilt
uses its CLI with `--enable-local-scripts --dump`. Sixteen synthetic
controls exercise positive, negative, missing, empty, wrong-object,
async fulfillment and rejection handling. Three additional guards check
valid reader acquisition (direct and getReader) and a custom source.

P = normal return; F = assertion failure; R/T/E = reference/type/other
error; U = incomplete or missing output. The number after the letter is
the assertion count. Strict overlap requires a successful Chrome case,
the same positive assertion count, and working prerequisite APIs for
negative tests. This excludes a nominally correct TypeError when every
valid custom source throws. It also excludes no-throw-only cases, even
when they are legitimate upstream successes. Failed guards or a positive
return when Chrome fails are inconclusive, not assertion failures.

Chrome 156.0.8078.47 passed 65/66 in both modes. The invalid source type
case failed on its first check. Eight of the 65 raw passes have zero
positive assertions, leaving 57 for strict comparison.

Both Chrome and Lilt batches use `tests/monitor.py`. Results include CPU,
disk free, writes, artifact growth, max individual RSS and sampled tree
PSS. Snapshots can miss short processes; these timings are not browsing
speed: Chrome runs both harnesses while Lilt uses concurrent processes.

## Snapshots

* CLI `03d33840` + worker `946ad1a5`: 11/66 normal returns, **7/66**
  strict (six default-reader, one general). Four apparent source
  validation successes fail the valid-source guard. Four assertion
  failures, 51 unsupported. See `results/946ad1a5.json`.

* CLI `03d33840` + worker `53e0cb8f`: 64/66 normal returns, **56/66**
  strict. Eight no-assertion returns matched Chrome but are not credited.
  Two failures: default-reader 27 (mode coercion), general 3 (source
  type coercion and exception identity). See `results/53e0cb8f.json`.

* CLI `03d33840` + worker `93d02ab6`: 66/66 normal returns, **57/66**
  strict. Excluded eight empty-assertion matches and one positive where
  Chrome failed the invalid type test. See `results/93d02ab6.json`.
