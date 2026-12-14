# Abort signals: offline Window diagnostic

40 synchronous [Web Platform Tests](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/dom/abort)
cases with no network calls, workers, iframes or timers. These are the
original test bodies, not an official wptrunner run. The runner also uses
[signal option tests](https://github.com/web-platform-tests/wpt/blob/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/dom/events/AddEventListenerOptions-signal.any.js).
See manifest.json for revision, SHA-256 and inclusive source lines (empty
ranges mean the entire file; null end denotes through EOF).

* All 16 synchronous controller, abort-event, reason and throwIfAborted
  checks in event.any.js, plus one synchronous static AbortSignal.abort
  test from AbortSignal.any.js.
* All 13 synchronous AbortSignal.any checks. Includes composition,
  ordering, intermediate signals, reentry, and reason identity. Omits
  one asynchronous timeout case from the shared helper.
* 10 signal listener options cases including removal, capture, once,
  dispatch order and both null-signal inputs. Omits recursive nested
  dispatch with no bounded stop when the feature is absent.

Run from the repository root:

    /usr/bin/python3 tools/wpt-abort/run.py --jobs 4 --binary build/lilt

Requires the sibling lilt-js worker, Python 3, Node, Chrome, curl and
tests/monitor.py. Pinned first-use downloads in .work/ are verified
before use; subsequent runs work from cache. Each engine batch logs
CPU time, RSS, sampled process tree PSS, disk space and writes. Short
processes can fall between samples. These are diagnostics, not browser
performance comparisons.

Chrome runs the original testharness.js and the same local reporting
adapter as Lilt; count, ordered test name digest and outcomes must
agree. The adapter reuses ../wpt-stream with original WPT predicates,
adds synchronous step_func error attribution, and treats the final
done() as a no-op because completion is emitted after the script. No
platform APIs are emulated. Lilt uses --enable-local-scripts --dump.

P = normal return, F = failed assertion, T/R/E = type/reference/other
error, U = incomplete or mismatched registration. The suffix is the
count of observed assertions. A strict pass requires a matching positive
assertion count and a passing Chrome case. Thirteen reporting controls
and five listener guards do not enter the denominator. Listener tests
also require working ordinary and signal-bound callbacks; capture and
once cases must pass corresponding callback controls. Adding a listener
during dispatch then aborting is also checked by dispatching again:
without this extra guard even ignoring the option can pass the original
first-dispatch-only test. Chrome 156 returned 40/40, 39/40 positive:
event #4 sets an unreachable handler after abort with no explicit
assertion, so remains inconclusive on both engines.

## Snapshots

* CLI cf520af5 + worker 8ede087e: 19/40 returned normally, 17/40
  confirmed, 8 failed, 13 unsupported (AbortSignal.any), 2 inconclusive
  (event #4 and signal-option #8; missing removal on redispatch).

* CLI 4a931d5d + worker 80e6d6cb: 40/40 normal, 39/40 confirmed,
  1 inconclusive (event #4). All assertion counts and outcomes match
  Chrome in this sample. All five independent listener guards passed.
