# Parser script identity and HTMLScriptElement · local comparison

**Not wptrunner.** 35 selected Window cases from ten HTML files in
[WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/html).
Selection is for self-contained checks with no external site requests, embedded
documents, cross-realm operations, eval or timing dependencies beyond a local
microtask. SHA-256 and 1-based inclusive line ranges are listed in manifest.json.
Missing test files download on setup, then browser inputs use file URLs only.

From the Lilt project root on Linux:

```sh
for engine in v8 quickjs; do
  env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-script/run.py --jobs 4 --engine "$engine" --binary build/lilt
done
env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-script/trace.py
```

Keep both workers, lilt-js-v8.required, lilt-markup and lilt-raster beside the
CLI. Freeze this set when builds are changing. The runner checks file hashes
before and after, and uses worker_identity.selected under a private XDG config
for each engine. Each browser batch has a separate tests/monitor.py record,
including disk, CPU and memory. These timings include harness overhead; short
runs may finish between memory samples. Not a performance comparison.

## Scope and audit

Seven complete files cover document.scripts, noModule IDL, noModule classic
execution, crossOrigin, referrerPolicy, supports and text. Three line-range
selections retain the parser-inline, dynamic-inline, nested and Promise cases
from Document.currentScript, the default detached element fetchPriority case
and the obsolete properties from historical.html. These are exact test bodies,
not the entire upstream fixtures in those three cases. Network/charset and
other external script tests, SVG, deferred module loading and document.write
are not represented in these counts.

Chrome runs each selected page twice, using the pinned upstream testharness.js
with a completion collector and then a small adapter with the same upstream
predicates. Both Lilt engines use that adapter in local script mode. The
adapter replaces the reporter with a DOMContentLoaded callback so the number
and position of original parser script elements remain unchanged. It uses
the synchronous and single-checkpoint reporting from wpt-mutation; the
currentScript setup option does not change the collector (no uncaught errors
expected). Chrome status, count and ordered name digest must agree. Missing
or mismatched Lilt registration earns no credit.

P/F = normal return/assertion failure; T/R/E = type/reference/other exception;
U = incomplete. Numbers count explicit assertions reached. Strict credit
requires a positive equal assertion count on a Chrome pass and the associated
positive identity, API or execution controls. In particular, a noModule test
that suppresses execution is not confirmed unless a matching classic script
actually executes. The controls and standalone trace are not WPT cases.

## Recorded runs

- 62b1c987 CLI with V8 e70425ed or QuickJS 843d83d4: both 19/35 normal
  returns, 18/35 strict; 11 assertion failures, 5 unsupported and 1 inconclusive
  (dynamic noModule negative without a passing positive). Chrome 156.0.8078.47
  35/35 in both modes. The live collection and parser inline identity passed;
  dynamic insertion, nested restore, Promise identity and IDL details did not.

## Separate Chrome-only project trace

trace.py generates one local parser, nested inline and sibling JS workload,
served via local file URLs in a disposable Chrome profile. The three variants
use no harness, the upstream harness loaded, and the adapter loaded. Relative
order of asynchronously generated and deferred external scripts can vary;
the report preserves raw order and also checks phase-to-identity bindings.
This is an observation of Chrome, not a Lilt result or upstream test.

All three variants agreed on the 17 phase bindings. Parser inline, classic
external, deferred and generated external scripts retained their own identity
in the Promise checkpoint. A dynamic inline script saw itself synchronously,
then its Promise observed the restored outer parser script. Load listeners
and DOMContentLoaded saw null. See results/chrome-156-trace.json.

## Candidate 681c98a0

QuickJS worker 79526a99 and V8 worker 95da3bcb each passed all 35 selected
assertion-bearing cases, as did Chrome: 35 shared, 0 one-sided, 0 neither,
no timeouts. These results don't cover general remote execution. Independent
local checks cover 23 lifecycle/limit cases on each worker; a separate private
HTTP/TLS gate covers 620 cases per worker.

Generated inline classic execution is confined to explicit, unsandboxed-by-CSP
local-file fixtures (at most 8,192 bytes per script, 32 KiB total, 16 scripts,
depth 4), not the GPU, public, network-trial or disconnected observer paths.
Static parser nodes come from a snapshot. Script collections are a limited
model rather than exotic objects; import maps aren't implemented.
