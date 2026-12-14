# Local static PNG microbenchmark

This measures **starting a fresh command, rendering one tiny, local, static
HTML/CSS document to an 800×600 PNG, writing it and exiting**. It does not
measure interactive browser startup, a persistent tab, page network load
time, frame latency, JavaScript, media, sandbox quality or general speed.
The Lilt command runs the C CPU Cairo renderer, not the full GTK window.
Chrome for Testing uses its separate multi-process headless browser,
`--disable-gpu`, and a brand-new isolated profile **on every launch**.
Chrome's mandatory process startup, initial profile setup and browser
services are present; Lilt has no matching profile cost. These are
intentionally different workloads apart from the page and output. Do not
use this result to infer a speedup for browsing or YouTube.

Run on Linux from the project root with system Python, psutil, Pillow,
a compiled `build/lilt` and Chrome for Testing on PATH (`CHROME` overrides it):

    export DISPLAY=:100 XAUTHORITY="$PWD/tmp/xauth"  # if using the project's private X server
    /usr/bin/python3 tools/perf/measure.py

The default result is ignored `tools/perf/.work/latest.json`. Review before
promoting it to a recorded baseline. Keep binary, fixture, CPU quota and
thermal/load conditions stable; pause other local builds. No cache flush.
Both children inherit the same CPU affinity and normal scheduling policy.
The capture commands run one at a time, never as a 30-worker benchmark.

* Warm one fresh process per engine, uncounted. Then eight measured pairs
  alternating first engine every pair. Compare decoded **RGBA bytes**, not
  PNG compression; verify fixed colors and viewport. A mismatch aborts.
* Wall time starts before process creation and ends when the process exits.
  The first nonempty PNG timestamp is a polling estimate (about 1 ms
  cadence, falling back to exit on fast runs), not first paint.
  Child CPU is an approximate OS accounting delta including waited children.
* Four **additional** interleaved pairs measure memory, not wall performance.
  Discover the observed descendant tree recursively, read Linux PSS and RSS,
  then wait 2 ms between scans. Sampling is non-atomic, slower for larger
  trees, and can miss transient descendants or higher peaks; this is the
  median of each run's **sampled** peak tree PSS. PSS apportions shared
  pages. Summing RSS overcounts them. Reject unavailable PSS rather than
  treating it as zero. Per-run coverage and one-second host observations
  are retained in the JSON along with engine and fixture identities.

## Recorded baseline: 2026-12-14 09:47 UTC, WTDLA Linux :100

See `linux-static.json` for the serial trials. All 26 output files decoded
to the same RGBA pixels; Lilt e5767665… and Chrome for Testing
156.0.8078.47 were on the same host. The 32-CPU host was shared and
about 30.8% busy during this run, without other known Lilt build jobs.
Median command time through exit was **41.35 ms vs 723.53 ms**; median
sampled tree peak PSS was **4.44 MiB vs 253.67 MiB**, respectively.
Memory trial sampling yielded 14–19 snapshots for Lilt and 47–56 for
Chrome with no observed PSS permission denials. Memory measurements are
lower-bound estimates, not precise peaks. This is a geometry-only page
without text, external assets, network, script, or real media. The CLI is
a much narrower program than Chrome, so the figures cannot predict
day-to-day browser performance or memory use.

