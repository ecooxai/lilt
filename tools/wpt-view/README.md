# CSSOM View and media queries · selected local comparison

**Not wptrunner.** 50 synchronous Window subtests from ten HTML files in
[WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/css).
Manifest line numbers are inclusive and 1-based; [] means the full file.
Pinned source bytes were checked against their Git blob IDs on selection.
Only missing test inputs are downloaded during setup and checked against
SHA-256. Both engines load local files with an 800 × 600 CSS pixel viewport.

From the project root after the host has enough headroom:

```sh
for engine in v8 quickjs; do
  env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-view/run.py --jobs 2 --engine "$engine" --binary build/lilt
done
```

Keep lilt-js, lilt-js-v8, lilt-js-v8.required, lilt-markup and lilt-raster
beside the CLI. Freeze the set if builds are changing. Both worker hashes
and the actual per-run selected worker are recorded. tests/monitor.py records
resources separately for each Chrome and Lilt batch. Short batches can
complete between memory samples; this is not a performance comparison.

## Selection

- 11 CSSOM View tests: the five top-level synchronous matchMedia cases,
  three MediaQueryListEvent constructor cases, one CustomEvent dispatch,
  one EventTarget/addListener interoperation check and a no-throw legacy
  listener test. Frame-resizing helpers and cases using them are omitted.
- 35 CSS media query serialization cases: complete match-media-parsing and
  aspect-ratio-serialization. Nine cases check already canonical strings.
  These test the media string, not evaluation of the feature or rendering.
- Four direct media evaluation cases: boolean prefers-color-scheme, boolean
  prefers-reduced-motion relative to no-preference, scripting enabled and
  boolean scripting. Excludes stylesheet insertion helpers and their tests.
- 12 project-only diagnostics in local.html: static dimensions, DPR, positive
  and negative query pairs, orientation, ranges, aspect ratio and resolution.
  These are **not** WPT and never contribute to the 50-case score.

Original selected test bodies and assertions are retained. Chrome runs both
the pinned upstream harness with a completion collector and a local adapter
using the same upstream assertion predicates. Both Lilt workers use that
adapter. Chrome count, ordered name digest and status must agree. An incomplete
registration, engine mismatch, truncation or script fault cannot earn credit.
These results do not cover layout, resize delivery, live changes, subframes
or device/display behavior beyond the requested CSS dimensions.

## Scoring

P/F indicate normal return/assertion failure; T, R, E denote type, reference,
and other exceptions. U marks incomplete or mismatched registration. Digits
count explicit assertions reached. Strict matches require a Chrome pass and
the same positive assertion count. The absence of an exception alone (P0)
does not qualify. For canonical serialization, additionally require working
normalization and syntax error controls instead of accepting a string echo.
For reduced-motion require both a known matching and nonmatching medium.
The min-width check requires independent paired thresholds; other guards
also record dimensions and object identity. Controls are separate from WPT.

## Recorded runs

- Baseline, CLI 681c98a0: [V8](results/95da3bcb.json) and
  [QuickJS](results/79526a99.json) each 0/50. The matchMedia function
  presence assertion failed; the other 49 rows are unsupported (type or
  reference errors). The 12 project diagnostics are also unsupported.
  Chrome 156.0.8078.47 returned 50/50 on the selected upstream rows;
  49 have explicit passing assertions. The listener-optional row only
  checks for absence of an exception. Project diagnostics: Chrome 12/12.
  All four monitored batches completed with no resource flags.
