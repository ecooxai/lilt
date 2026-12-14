# Wide static CSS comparison (independent of the first 42)

This is an exploratory **129-pair** WPT sample, not a web-platform
conformance score. No original test case from the earlier 42 is included.
The [WPT reftest rule](https://web-platform-tests.org/writing-tests/reftests.html)
compares a page with its reference in the **same** engine at 800×600.
Here both engines run unmodified local files, not wptrunner. File URLs
use .xhtml for .xht files so Chrome selects the XML MIME type. No claim
about content negotiation or Lilt's XML parser follows. Chrome for Testing
uses a fresh headless profile with GPU disabled. Lilt uses its CPU PNG CLI
without enabling scripts. Neither uses the user's browsing session.

## Exactly what was selected

See manifest.json for all paths, revision, per-file SHA-256 digests, per-
category selection counters and exclusions. Tests were frozen before
rendering. Source: web-platform-tests/wpt at
`9c8fd7bacaf0f7f00945ca2907a271370c275eb8`. See sample.py for the complete
preselection rules; it writes a candidate in .work/ and never changes the
manifest. Use the **manifest**, not a regenerated candidate, for comparison.

* Top-level files only in CSS2/selectors, normal-flow, margin-padding-clear,
  borders, backgrounds, text, fonts, and in css-color and css-display.
* Eligible names end in .xht, .xhtml or .html. Skip names containing ref,
  file paths in the previous sample and safety-filtered filenames.
  Order by SHA-256 of revision + colon + path. Inspect up to 80 candidates
  per category; take the first 18 eligible pairs per category. Stop without
  filling one category from any other. This stratified sample is **not**
  weighted by web usage or population size. No render results inform selection.
* Require one local match reference with a simple path, not a mismatch,
  chained reference or byte-identical self-test. Basic source filters reject
  files over 16 KiB, scripts, events, resource dependencies, Ahem, animations,
  interactive cases, fuzzy directives, timeout/crash/fuzzer/security markers
  and other unsuitable cases. See the exact expressions for limits; these are
  heuristics, not a complete WPT metadata parser. The WPT assertion metadata
  field itself is not an assertion failure. No unavailable downloads affected
  this fixed sample.
* Totals: selectors, normal flow, margin/padding/clear, borders, CSS color
  and display each 18; backgrounds 6, CSS2 text 7, fonts 8. There are 211
  distinct test/reference files plus two additional color controls.

## Reproduce on Linux

Requires /usr/bin/python3 with Pillow, Node 20+, curl, Chrome for Testing
(`google-chrome` in PATH or set CHROME) and the C browser build.
The runner reuses the static cohort's CPU/RSS monitor and job limiter and
the dynamic cohort's isolated Chrome driver (normal mode). For a given
Lilt build, from this directory:

    /usr/bin/python3 run.py chrome
    LILT_JOBS=12 /usr/bin/python3 run.py lilt --binary ../../build/lilt
    /usr/bin/python3 audit.py ".work/$(cat .work/chrome.latest)" ".work/$(cat .work/lilt.latest)"

The CLI treats missing output as an error, not a pass. Empty/uniform frames
are flagged separately even if equal, and count against the denominator
for the guarded score. The independent solid red and lime controls must
have the correct color at a known position. All trials save image data,
CPU/RSS samples and summaries under ignored .work/. Timings are **not**
a performance comparison: Chrome uses a single profile and navigation with
frame waits, whereas Lilt launches concurrent isolated CLI processes.


## Recorded experiment (WTDLA Linux, 2026-12-14 10:15 UTC)

| Group | Pairs | Lilt aa089aea | Chrome for Testing 156.0.8078.47 |
|---|---:|---:|---:|
| CSS2 selectors | 18 | 3 | 18 |
| CSS2 normal flow | 18 | 12 | 18 |
| CSS2 margins, padding, clear | 18 | 15 | 18 |
| CSS2 borders | 18 | 13 | 18 |
| CSS2 backgrounds | 6 | 6 | 6 |
| CSS2 text | 7 | 0 | 7 |
| CSS2 fonts | 8 | 5 | 8 |
| CSS color | 18 | 4 | 17 |
| CSS display | 18 | 5 | 13 |
| **All fixed pairs** | **129** | **63** | **123** |

All 63 Lilt matches are in the 123 Chrome matches. Raw: **48.84% vs
95.35%**. The two uniform Lilt results already differed from their
references, so the blank guard did not alter the raw count. Chrome's
six mismatches are retained; this file-mode environment is not evidence
of official upstream failure. Capture times were 1.378 s (12 concurrent
Lilt jobs) and 26.712 s (one Chrome process). See results/*.json.

A visual audit of all 63 jointly matching thumbnails flagged six obvious
cross-engine discrepancies, including incorrect colors, missing font
styling, visible list marker, stretched table and uncentered content.
That leaves **at most 57/129 (44.19%)** visually plausible, not a second
WPT score. Only one matching test screenshot was pixel-identical across
engines; text rasterization routinely differs. No test or result was
deleted. See results/review.json for the original indices and flags.
The contact sheets are generated by audit.py (Chrome left, Lilt right).
Do not silently reuse flags when a different binary is tested.
