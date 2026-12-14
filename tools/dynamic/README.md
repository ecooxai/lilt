# Dynamic WPT smoke cohort

These are **22 separate upstream CSS reftest pairs**, not additions to
the 42-case static score. Each test uses a synchronous inline classic
script; no external JavaScript, DOM testharness.js or network resources
are needed. The fixed set in manifest.json is from WPT commit
`9c8fd7bacaf0f7f00945ca2907a271370c275eb8`. We looked for names indicating
a change or mutation in selected CSS directories, then retained reviewed
single-reference, resource-independent, synchronous examples. Deferred
cases, event-driven tests, fuzzy tests and fuzzer-derived cases were not
selected. This is not a random sample, WPT-wide rate or wptrunner result.

Linux: from this repository after building both `build/lilt` and its sibling
`build/lilt-js`, use system Python with Pillow, curl, Node 20+ and Chrome for
Testing (google-chrome or CHROME). Examples:

    /usr/bin/python3 tools/dynamic/run.py chrome
    /usr/bin/python3 tools/dynamic/run.py lilt --jobs 8

Only opt in to the reviewed **local** scripts; the helper is located next to
the specified binary. Nothing here changes the normal browser script policy.
Tests and references are downloaded with revision and SHA-256 pinning, then
copied byte-for-byte to local files (.xht named .xhtml) for both engines.
All captures are 800×600. The Chrome process is headless, with its own
temporary profile. No login or interactive browser is involved.

* Compare each page to its own reference in the same engine using exact
  RGBA. Reject blank frames; retain failures in the denominator.
* Separately capture each test with scripting off, as a sanity check.
  Raw equality without different output in the disabled control is
  INCONCLUSIVE, not a demonstrated dynamic pass: some tests toggle a
  state without changing their final output. For Lilt, a positive script
  count and a zero count for that negative control are both required.
* The measured time includes negative controls and process overhead.
  The Chrome and Lilt harnesses have different lifecycles; do not compare
  these times as application performance.
* Reproduction logs and exact output images go under ignored `.work/`.
  Results retained in `results/` include every selected case, the revision,
  browser version or executable hashes, timings, statuses and pixel counts.

Chrome uses the native DevTools script-execution toggle only on the
separate negative-control navigation. It re-enables execution after the
load event so the harness can observe fonts and two animation frames.
Original documents and scripts are never rewritten. The three unchanged
Chrome controls (min-height, max-height and preceding whitespace) are
included in the 22 raw matches but not the 19 demonstrable visual changes.
