# Static HTTP(S) origins and serialized URLs

**Scope:** local comparison of selected [WPT URL vectors](https://github.com/web-platform-tests/wpt/blob/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/url/resources/urltestdata.json),
not a complete WPT run. No links in the input data are loaded. Inputs and
bases are data only, not navigation targets. The original [origin test](https://github.com/web-platform-tests/wpt/blob/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/url/url-origin.any.js)
compares URL.origin; the [constructor test](https://github.com/web-platform-tests/wpt/blob/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/url/url-constructor.any.js)
checks href **and** other attributes. Only those two named fields are
measured here, separately. This does not test Lilt's JavaScript bindings,
navigation, opaque origin policies, network isolation or site security.

## Inputs and method

The upstream JSON has 987 objects and 146 comment strings. Before the first
run, 70 benign examples with explicit origin and href expectations were
selected manually. The zero-based indexes, including comment strings, are
listed by category in `run.py`. The original file SHA-256 is verified before
use. Only successful HTTP(S) cases with ordinary hostnames, ports, path,
query, fragment, IDN and standard IP forms are included. No credentialed,
invalid, adversarial, special-scheme, stress, cross-document or JS-only
cases. These examples are not a representative distribution; multiple
paths share the same origin. No pass-based exclusions.

* Lilt: call the actual C `origin_init` and `origin_string` directly on
  absolute inputs, then independently `resolve_url(base, input)` for all
  vectors and measure the origin of its output as well as the serialized
  string. Link production translation units with section GC and GIO; no
  substitute parser, rewriting or HTTP requests. Raw origin has no meaning
  for relative inputs. The direct and resolved absolute checks overlap,
  not 100 separate vectors.
* Chrome for Testing: a fresh, private, headless, offline HTML fixture
  loads only the supplied input and base. Native `new URL(input, base)`,
  passing undefined for null base, is compared to the same expectations.
  Original active browsing sessions, interactive displays and devices
  are not used.
* Each score in the JSON is [exact matches, measured vectors]. Missing
  output is not a pass. Reports include pinned source hashes, complete rows
  and monitoring summaries.

## Reproduce

From the Lilt project root with a C compiler, pkg-config, GTK3, libsoup3,
GIO, Chrome for Testing, Python with psutil, and curl for the pinned data:

```sh
/usr/bin/python3 tools/wpt-origin/run.py
```

The driver runs each build and parser command under `tests/monitor.py`
automatically. It stops on missing samples, flags or command errors. Logs are
under project `tmp`; the printed run directory under ignored `.work/`
contains `report.json`. The process may finish before the next 1 s sample.
Zero sampled PSS is **unavailable**, not zero memory usage. Child CPU,
per-process max RSS and block writes come from Linux exit accounting.
The two programs have different startup paths; these are diagnostic
resource checks, not browser speed or memory benchmarks.

## First snapshot (Linux, origin.c eed2e22a, net.c b7916241)

| Measure | Lilt | Chrome 156.0.8078.47 |
|---|---:|---:|
| Origin of 50 absolute inputs | 50/50 | 50/50 |
| Origin after resolving 20 relative inputs | 20/20 | 20/20 |
| Serialized absolute URL | 28/50 | 50/50 |
| Serialized relative URL | 19/20 | 20/20 |
| All origins after resolution | **70/70** | **70/70** |
| All serialized URLs | **47/70** | **70/70** |

Of 23 serialization differences, 19 involved a missing slash for an empty
path (10 otherwise exact, 7 also with IPv6 canonicalization differences,
1 mixed-case hostname, 1 explicit default port). Two more retained only
default ports. Two decoded existing escapes in path text. See
`results/b7916241.json` for exact row indices and values.

The first monitored link attempted to keep all GTK/libsoup exports and
failed due to unrelated UI symbols (1.487 s, CPU 1.478 s, max RSS
70,156 KiB, sampled PSS 38.86 MiB, writes 0.141 MiB, artifact growth
0.002 MiB, disk free 1,008,144.95 MiB, no resource flags). Linking only
the required GIO functions fixed the test driver. No browser edits.
The successful build took 1.135 s, C driver 0.019 s, Chrome version probe
0.034 s and headless comparator 0.484 s, with zero monitor flags. The
short-job PSS samples do not represent peak browser memory.

## Follow-up snapshot (origin.c 67539f9a, net.c 766d314a)

The C resolver now serializes a normalized web authority, brackets and
compresses IPv6, elides default ports, handles a missing path, and preserves
percent escapes during relative resolution. Both Lilt and Chrome match
all 70 selected origins **and** all 70 selected hrefs (50 absolute + 20
relative). See [full rows](results/766d314a.json). The build and C driver
took 1.288 s and 0.017 s; the version and Chrome probes took 0.049 s and
0.483 s. Zero monitor flags. Separate synthetic loopback HTTP/TLS echo
tests proved the HTTP transport also preserves escaped path/query spelling
and omits fragments. These results do not cover the full URL standard.
