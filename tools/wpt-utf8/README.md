# Encoding diagnostic: UTF-8 with mixed codec coverage

Eight [pinned WPT Window scripts](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/encoding)
test default encodings, surrogate conversion, encode/decode round trips, BOM
handling, end of input, fatal errors, recovery and streaming. The scripts
are complete, not subsets edited to fit the current codecs. All 72 registered
subtests count: 56 require only UTF-8, 13 UTF-16, one both UTF-8 and UTF-16,
and two UTF-8 and Big5. Labels are descriptive and do not select passes.

This is a small targeted diagnostic, not a random sample or the full WPT
suite. Only synchronous stand-alone scripts run, not worker contexts,
Web IDL, shared/detached buffers or scripts requiring external helpers.
A ninth script, `encodeInto-tail-unmodified.any.js`, is recorded separately
in the manifest. Its extended stress workload exceeded the isolated Chrome
collector's 7-second page limit (7.933 s overall, 762.9 MiB peak sampled
PSS). No Lilt result or pass/fail inference is possible for that case;
it is not included in the shorter diagnostic.

## Reproduce

From the project root on Linux with /usr/bin/python3, psutil, curl, Node
and Chrome for Testing:

```sh
/usr/bin/python3 tools/wpt-utf8/run.py --jobs 6
```

Use `--binary /path/to/lilt` for a preserved snapshot; keep the corresponding
`lilt-js` alongside. The driver verifies both executable hashes before and
after, and SHA-256 of the original WPT scripts and harness. Each run prints
an ignored output directory under `.work`. Use only vetted local inputs.

## Method and limits

Chrome runs each unchanged script with the pinned full testharness.js and
then again using the same synchronous adapter as Lilt. The adapter, Chrome
collector and local CLI driver are shared with `../wpt-dom`. Test predicate
functions are taken verbatim from testharness.js; registration, counting
and reporting are local. No API under test is replaced. Chrome's two runs
must agree on ordered names, counts and outcomes. Lilt uses the real CLI
with `--enable-local-scripts --dump`; no remote scripts are enabled.

P means returned normally, F assertion failure, R/T/E reference/type/other
error, U absent or incomplete output. The numeric suffix reports assertion
count. Raw returns are reported separately. A strict pass requires the same
positive assertion count as a passing Chrome case. A pass where Chrome
failed is inconclusive, not proof Lilt failed. Positive, negative, zero-
assertion and missing-API controls are outside the denominator. For fatal
decoder tests expecting only a TypeError, a separate successful decode of
valid bytes with the same encoding in fatal mode is required for credit.

The runner calls `tests/monitor.py` for the private headless Chrome runs
and separately for the Lilt pool. CPU, disk free, writes, shared artifact
growth, max individual RSS and sampled process-tree PSS are in the reports.
One-second samples can miss short processes; timings and RAM here do not
compare browsing performance or describe peak memory.

## Snapshots

* CLI `5ce6c171` + worker `3b3d905e`: 55/72 normal returns, **54/72**
  confirmed matches vs Chrome 156.0.8078.47 at **69/72**. Within UTF-8 each
  returned 55/56, but only 54 matched: DataView input threw in Lilt;
  Chrome failed the fatal-stream BOM reset expectation that Lilt met. The
  remaining 16 cases depend on UTF-16 or Big5. See `results/3b3d905e.json`.
* Worker `a166c98c`: 72/72 returned normally, **69/72 strict**. The same
  three Chrome fatal-stream BOM reset cases are inconclusive (one UTF-8,
  two UTF-16). The new decoder accepts DataView windows and bounded
  streaming input for UTF-16LE/BE and Big5, with the latter using the
  WHATWG index. See `results/a166c98c.json`. These are selected subtests.
