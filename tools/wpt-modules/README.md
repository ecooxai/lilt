# Local ES module diagnostics (project fixtures, **not WPT**)

These 27 examples were written for Lilt. Do not include them in any WPT
numerator or denominator. They compare actual execution traces with
independent expectations and Chrome, not browser startup, remote-site
loading or the accuracy of the screenshot.

* Execution (9): inline and external strict mode, .mjs, classic/module
  order, ready/load events, scope isolation and duplicate evaluation.
* Bindings (6): named/default/aliased imports, namespace, mutation,
  explicit and star re-exports.
* Graphs (4): nested dependencies, shared side effects in a diamond,
  cyclic imports, a shared module map between external and inline code.
* Metadata (3): only URL path suffix checks, not origin equivalence.
* Async (5): microtasks, top-level await, awaited dependencies, declared
  dynamic import, and static/dynamic namespace identity.

## Reproduce

At the project root, with /usr/bin/python3, psutil, Node and Chrome:

```sh
/usr/bin/python3 tools/wpt-modules/run.py --jobs 6
```

Use `--binary /path/to/lilt` for a frozen pair with adjacent `lilt-js`.
Keep fixtures vetted and local. Each run writes an ignored `.work`
directory, verifies fixture and executable hashes, and wraps both
batches with `tests/monitor.py`. The reports record CPU, individual max
RSS, sampled tree PSS, disk, writes and flags. Subsecond samples can miss
peaks. Lilt runs multiple concurrent one-off CLI processes; Chrome uses
one profile and includes a settling interval. Do not compare timings.

## Scope

Each case uses original synthetic scripts, with explicit relative
`modulepreload` declarations for all external sources, including roots
and transitive dependencies. Lilt reads only these local HTML/JS files
with `--enable-local-scripts --dump --screenshot`. This is not an online
module test and does not establish import-map, worker, cross-origin,
cached, failure-recovery or arbitrary network graph support.

Chrome runs in a dedicated headless profile with unchanged file/CORS
protections. Its entry HTML adds only a base URL so the same relative
paths resolve to a transient 127.0.0.1 server. This server serves only
the exact generated JavaScript strings with explicit CORS and JavaScript
MIME headers, no directory browsing or host files, then stops. No
third-party scripts. Direct top-level loopback navigation had timed
out on this host; this fixture arrangement keeps script bytes identical.
Chrome reads document.title 60 ms after load. Pending work that did not
settle by then cannot count as a match. Lilt must exit successfully,
report positive script execution and produce the same ordered trace.
Three separate controls: classic-only code, preloading without evaluating,
and an unenabled Lilt run which must leave the initial title untouched.

## Frozen results

| Pair (CLI + worker) | Lilt matches | Chrome matches |
|---|---:|---:|
| `936dbb98` + `fd73aa58` | 0/27 | 27/27 |
| `c038626e` + `b694376c` | 27/27 | 27/27 |

See `results/` for full digests, controls, execution traces and metrics.
