# Request: offline Window diagnostic

This benchmark runs **183** selected constructor, method, URL, header and
body checks from [12 WPT sources](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/fetch/api/request).
It tests JavaScript objects locally. No request is sent, including to the
URLs in the fixtures. No fetch calls, remote script execution, service
workers, shared buffers, security cases, packet-level tests or large loads.
Passing this diagnostic does not establish real network interoperability.

## Coverage

`manifest.json` specifies SHA-256 and selected one-based inclusive source
lines; empty ranges select the whole file, null end means through EOF.
The identical selected bytes run in all modes, with no modified assertions.
Seven files are complete .any.js bodies. Five use excerpts:

* `init-001`: 42 method and option registrations, omitting the server-
  dependent referrer input table and its dictionary entry. The cache
  registration is also excluded (see below). Includes all 21 method checks.
* `init-003`: one standalone absolute-URL check with query and fragment,
  its original default expectations and the pinned checkRequest helper.
  The other three checks depend on server-substituted initialization.
* `headers`: seven ordinary header copy, override, identity and type checks;
  not the header policy suite.
* `init-priority`: four constructor cases before the network operations.
* `consume`: 39 Request cases and the pinned stringToArray and
  validateBufferFromString declarations; six Response-only cases omitted.

Full files: structure (24), init-002 (8), init-contenttype (18),
consume-empty (14), constructor-init-body-override (2),
clone-readable-stream-body (1) and init-stream (23).

## Reproduce

On Linux with /usr/bin/python3, psutil, Chrome for Testing, Node and curl,
run at the project root:

```sh
/usr/bin/python3 tools/wpt-request/run.py --jobs 6
```

Use `--binary /path/to/lilt` for a frozen binary and its matching adjacent
`lilt-js`. Executable digests are compared before and after. Only vetted
local fixtures are appropriate; curl downloads pinned missing inputs
during preparation. Each comparison prints an ignored `.work/` directory.

## How to read results

Chrome runs both the full testharness.js with a completion collector and
the same local adapter as Lilt. Their ordered name digest, count and
outcomes must agree. The adapter from `../wpt-stream` uses the original
WPT predicate and rejection functions with custom registration, promise
scheduling and reporting. No Request method is polyfilled. This is not
an official wptrunner run. Lilt runs `--enable-local-scripts --dump` on
local HTML, not in a network origin. The default base is a file URL.

P means normal return; F means assertion failure; R/T/E mean reference,
type or other error. U is incomplete or mismatched registration or
transport. The numeric suffix counts assertions. A strict pass requires
the same **positive** count as a passing Chrome test. Eleven synthetic
controls plus constructor guards for default, POST, stream, priority and
copy inputs are outside the count. Negative stream and priority cases
require successful constructor controls. A return without positive
assertions or disagreement with a prerequisite or Chrome pass is
inconclusive. Chrome 156.0.8078.47 returned 182/183, with one failure
on empty FormData text and 13 zero-assertion successes (three priority
and ten duplex checks). This leaves 169 comparable positive passes.

The runner wraps each browser batch with `tests/monitor.py`. Reports
record CPU, sampled tree PSS, max individual RSS, disk free, writes and
shared artifact growth. Samples may miss short processes. Chrome runs
two harnesses and Lilt runs parallel processes; the durations and memory
figures are diagnostic, not a direct performance comparison.

## Snapshots

* CLI `7d66823a` + worker `d4121f45` before Request: 0/183, 10 assertion
  failures, 173 unsupported. See `results/d4121f45.json`.


* CLI `e92aa30e` + worker `387a188c`: **180/183** normal returns,
  **168/183** positive matches, 12 matching zero-assertion returns.
  Both browsers failed on empty FormData text. Lilt threw TypeError
  cloning a streamed Request and copying an existing streamed Request
  without explicit duplex. See `results/387a188c.json`.

* CLI `e92aa30e` + worker `01281dc8`: **182/183** normal returns,
  **169/183** strict positive matches. Both stream cases now match:
  the clone case has four assertions and inherited duplex is a no-throw
  case. All 183 results match Chrome including 13 zero-assertion returns
  and the shared empty FormData failure. See `results/01281dc8.json`.

## Registration audit

Initially the original init-001 registration dictionary included line 90.
Its top-level `var caches` collides with Window.caches on Chrome: no
cache options were registered there. Lilt registered five extra names,
making its ordered-name digest differ. The driver rejected all 42
comparisons for this file, not 42 assertion failures. See
`results/387a188c-unpaired.json` and the corresponding registration log.

Rerunning both frozen pairs with **only that line removed** from the
previous excerpt gave identical ordered names and assertions across all
42 shared cases on the candidate. All 183 reference names and results
were unchanged before and after, as were baseline grades and the other
141 candidate outcomes. No credit for cache options; no engine change.
