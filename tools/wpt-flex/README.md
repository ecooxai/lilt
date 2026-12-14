# 100 independent static CSS Flexbox reftests

Local diagnostic, **not a full WPT rate or a wptrunner run**.
The files in `manifest.json` are the original bytes of unmodified tests and
references from [css/css-flexbox](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/css/css-flexbox)
at revision `9c8fd7bacaf0f7f00945ca2907a271370c275eb8`, pinned by SHA-256.
The manifest records the hashes, not the file contents. Sources are fetched
on demand into ignored `.work/`.

## Sample

The manifest was frozen before capture. The same `wpt-wide` static filters,
driver, monitor and comparator are reused. Of 1,107 top-level HTML/XHTML
names not containing "ref", 1,053 remained after filename-level exclusions
and excluding prior basic and wide cases. SHA-256 of revision + ":" + path
orders the candidates. Take the first 100 eligible pairs within the first
400 names; stop at 100. There were 207 decisions: 56 excluded for resource
or interactivity markers, 49 for conservative safety markers, 2 for unsuitable
references and 100 included. No unavailable retrievals; 176 distinct files.
The filter requires one simple local match, no mismatch or chained reference,
no scripts, external dependencies, Ahem, controls, manual interaction, fuzzy
metadata, crash/security/stress/fuzzer cases or bodies larger than 16 KiB.
These are heuristic filters, not a full WPT manifest parser; source filters
favor simpler tests. No selection by render result. `flex.py select` generates
a new scratch candidate only. Use the checked-in manifest for reproduction.

## Method

Both engines open the same files at 800×600. As in the wide suite, `.xht`
uses `.xhtml` filenames for local MIME handling; there is no content rewrite.
Chrome uses headless CPU mode in a private profile. Lilt uses its CPU
screenshot CLI, with no script opt-in. The red/lime controls run separately
and are excluded. RGB and alpha must match the same engine's reference
exactly. Raw equality does not prove accurate rendering: uniform captures
are flagged even if equal, and two broken layouts can look alike.
`review.py` also compares the test image (not the reference) across engines
and generates a triptych for each nontrivial apparent match: Chrome, baseline,
candidate. A second visual review flags conspicuous differences, not ordinary
text antialiasing; it is an upper bound, not another standards pass rate.

## Run from this directory

Use Python 3 with Pillow, Node 20+, curl, Google Chrome for Testing
(`google-chrome` or `CHROME`) and two immutable CLI binaries:

```sh
/usr/bin/python3 flex.py chrome
chrome=.work/$(cat .work/chrome.latest)
LILT_JOBS=10 /usr/bin/python3 flex.py lilt --binary /path/to/baseline
before=.work/$(cat .work/lilt.latest)
LILT_JOBS=10 /usr/bin/python3 flex.py lilt --binary /path/to/candidate
after=.work/$(cat .work/lilt.latest)
/usr/bin/python3 review.py "$chrome" "$before" "$after"
```

All captures, monitor samples, raw comparisons and generated contact sheets
remain in `.work/`. Timings measure capture only. Chrome runs serially with
navigation waits; Lilt uses ten independent CLI processes. These durations
are **not** browser performance comparisons. Do not apply old visual flags
to other builds.

## WTDLA Linux snapshot · 2026-12-14

| Capture | Raw equal | Nonuniform match | Obvious false matches | At most visually plausible | Shared match + exact Chrome test image |
|---|---:|---:|---:|---:|---:|
| Chrome for Testing 156.0.8078.47 | 100 | 98 | n/a | n/a | 98 |
| Lilt 4601ce0f | 23 | 22 | 11 | 11 | 1 |
| Lilt 1777dbad | 34 | 33 | 9 | 24 | 2 |

Each denominator is **100**. The comparison with Chrome passes is 22/98
before and 33/98 after the uniform guard. The two Chrome uniform pages were
not discarded. This check does not establish that uniform output is wrong.
The full exact cross-engine image rule is much stricter than WPT due to text
rasterization. Capture durations were 28.090 s / 1.952 s / 1.954 s respectively.

Twenty guarded matches gained, nine lost. Of the losses, six were visually
wrong before (gap cases); three lost credible output: zero-based #5 nested
column minimum height, #43 table used width, #80 safe overflow positioning.
Remaining false matches include #26 and #47, where both test and reference
miss indexed child colors. Review notes are build-specific, based on the
contact sheets and selected full-size crops (not a feature certification).
See `results/review.json` for status, per-case pixels and flags.

## Follow-up audit · 3431b70f

The same 100 cases produced **52 raw equal comparisons, 51 nonuniform
matches, 46 mismatches and 3 uniform results** (one of the uniform results
was equal). All 51 nonuniform matches were among Chrome's 98. Two of those
51 Lilt test screenshots were pixel-identical to Chrome. Capture took
1.840 s with 10 jobs. All 176 input SHA-256s and both controls were verified
per run and the original pixel difference counts independently recomputed
from archived PNGs. No recapture or change to the manifest.

Compared with 1777dbad, 19 nonuniform matches were gained and one lost.
The previous regressions #5/#43/#80 are visually fixed, and the indexed
item colors in #26/#47 are restored. The latter shot lacks Chrome's
horizontal scrollbar, noted separately from item geometry. New loss #51:
an empty table item renders a 500px-wide green bar, not the 100px square
specified by its flex basis. Six false matches remain apparent: baseline
alignment #7/#19/#77/#93, vertical writing #17 and missing stacks #48.
That leaves **at most 45/100 visually plausible**, not a WPT score.

**Correction to the first audit:** the 1777dbad #12 centering flag was
incorrect. The text spans x=[374,427) both there and on 3431b70f versus
[373,427) on Chrome. The original 4601ce0f misalignment was real ([8,61)).
For 1777dbad, use 8 obvious false matches and at most 25 plausible, not
9 and 24. No raw or nonuniform count changed. The original report has been
preserved. See `results/review-3431b70f.json` for the corrected comparison.
