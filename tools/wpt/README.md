# Small static WPT comparison

The code in this directory drives tests. It is **not** linked to Lilt.
No Chromium process or API participates in Lilt rendering. Chrome for Testing
is a separate external comparator. No personal browser profile is used.

From the Lilt repository on Linux, with curl, Node 20+, system Python 3
(with Pillow) and Chrome for Testing in PATH:

    export DISPLAY=:100 XAUTHORITY="$PWD/tmp/xauth"  # if using the private project X server
    /usr/bin/python3 tools/wpt/run.py chrome --file
    /usr/bin/python3 tools/wpt/run.py lilt --file

Set CHROME to an alternative Chrome executable if needed.
The loopback HTTP server exposes only allowlisted static fixture bytes, not
the working directory. Fixtures are downloaded from the WPT repository at
the commit and SHA-256 hashes in manifest.json. Generated PNGs,
immutable source caches, and runtime output live under ignored `.work/`;
do not distribute the temporary Chrome profile. The latest reports are
`.work/chrome.json` and `.work/lilt.json`; unique per-run directories retain
the screenshots, per-process-group CPU/RSS samples, inputs and results.

## Scope

This is **not** the WPT suite, wptrunner, a conformance certification or
a representative sample of the entire platform. The manifest fixes a small
convenience sample of upstream CSS2 and CSS Color static reftests.
We sampled early files in selected basic property/selector families and
retained candidates with exactly one match reference, no script, no
reftest-wait, no fuzzy comparison or detected external resources or Ahem
dependency. It is frozen for both browsers before comparing results.
DOM/testharness.js, dynamic reftests, HTTP/TLS semantics, media, platform
integration and Chromium’s own suites are **not** measured here.

[Upstream reftest rules](https://web-platform-tests.org/writing-tests/reftests.html):
every pair compares its test to its own reference rendered **in the same
browser**, pixel-for-pixel at 800×600. No cross-browser pixel equality is
required. As extra sanity checks two independent 60×60 color controls must
be distinct and correct, all requested pages must reach the server in HTTP mode and every
blank (uniform-color) image is flagged EMPTY rather than counted. A MATCH
still can be a false positive if both pages fail to render the same feature.
Review any suspicious matches visually. Serving XHTML as application/xhtml+xml
does not by itself establish that a browser implements XML parsing.

Chrome uses a fresh, isolated X11 process with a private control pipe
and an 800×600 viewport; screenshots wait on page load, fonts and two frames.
Lilt's static CLI renders one URL per launch. Capture durations and 1-second
Linux process-group samples are diagnostics, **not** comparable performance
benchmarks. RSS sums can count shared memory more than once, and short
processes can be missed. A speed claim requires equivalent process lifecycle,
identical content verified to render correctly, warmups, repeated runs and
a memory metric accounting for sharing.

## Reproduced 2026-12-14 (WTDLA Linux, display :100)

* WPT revision `9c8fd7bacaf0f7f00945ca2907a271370c275eb8`, 42 pairs
  (66 distinct upstream files; two additional render sanity checks).
* Chrome for Testing 156.0.8078.47: 42/42 same-engine exact matches;
  Lilt at `f881bc6`: 42/42, up from 33/42 before the CSS/layout fixes.
  Zero exclusions from the fixed manifest after running; zero EMPTY images.
  7.859 s and 4.601 s capture durations respectively, **not a speed comparison**.
  Per-case logs and binary identity in `results/`.
* Both used local file URLs with upstream bytes untouched. The runner writes
  `.xht` pages as `.xhtml` to select XML in Chrome. In this environment Chrome
  timed out on the first loopback HTTP navigation, so the matching runs above
  used `--file`. Omit the flag only for an independent loopback-mode run.
  A match here does not verify MIME, network behavior or XML parsing.
* A side-by-side thumbnail review found visible test content, expected green
  text, geometry and no obvious empty-page matches. Running
  `/usr/bin/python3 tools/wpt/audit.py CHROME_OUTPUT_DIR LILT_OUTPUT_DIR`
  also checks for suspicious cross-engine missing colors or low pixel counts,
  not part of WPT. It flagged one intermediate green text edge shade in
  type-selector-001. The text was green in both browsers (734 and 652
  green-dominant pixels respectively); the two engines differ in font
  rasterization and some layout, e.g. blockquote indentation. This is **not**
  pixel parity with Chrome. Each engine matched its own reference.


### Independent Chromium Blink cohort

Use `LILT_TEST_SUITE=blink` before either file-mode command to switch
from WPT to 16 Chromium-specific static fast/ test and -expected.html
pairs (upstream revision a24da0874d7908cf5c45098960b407fb94e9f308).
The set is a fixed small selection from successfully downloaded static
pairs, not a random sample or a full Blink run; some candidate downloads
were unavailable/rate-limited before the set was fixed.
The Blink results and WPT results must **not** be combined.

Chrome 156 matched 16/16 (6.299 s). Lilt binary af82c20… matched
4/16 nonblank pairs (3.520 s); three of the 16 involved uniform output
and are counted against it. One of the uniform pairs had zero pixel
difference because both were blank; it is **not** a pass. Cross-engine
visual review showed incorrect line stacking in
inline-block-tricky-baselines and an overly wide outline in
outline-small-visual-overflow despite same-engine equality. Only
display-no-show-hide and font-family-initial looked plausible after
manual review; default styling may itself obscure unsupported properties.
Two visually plausible pairs out of 16 is **not** proof of CSS support.

Set `LILT_JOBS=30` for concurrent **correctness only** runs of Lilt in
file mode. It defaults to one worker, capped at 30, CPU affinity and
detected quota. Chrome intentionally uses only one private profile and
job. Run performance measurements separately.

### Second layout iteration (2026-12-14)

Following inline formatting, table/flow, outline and gradient work, Lilt's
fcbc247… binary reached 42/42 WPT and 16/16 nonblank Blink **same-engine**
matches in separate 30-worker correctness runs. See results/*fcbc247.json.
The previous low baseline above is retained deliberately. Cross-engine
thumbnail inspection still showed font and geometry differences, including
radial-gradient positioning, so these matches are not pixel parity with Chrome.

