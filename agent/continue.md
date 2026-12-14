# Lilt handoff · 2026-12-14 UTC

Primary checkout ~/project/lilt (symlink under ~/repos), branch
gpt-6.3-astra/lilt. C11 only, no embedded web engine. No remote push.
Read AGENTS.md, inspect git status and worktrees first; preserve other work.
The user's daily browser target is at least 99/100 relative to Chromium at
100. This record is a development checkpoint, **not completion**.

## Verified

- Linux display :100; never capture other applications. Native CPU GUI,
  page navigation, scrolling and tabs. The GL compositor was checked using
  an isolated framebuffer on :100 llvmpipe and :0 Tesla T4. No physical
  camera, mic or screen recording. Mac offline, Android untested.
- Initial DOM/style and CLI: 33/42 selected WPT file pairs, then 42/42
  (f881bc6). Chrome 156: 42/42. Early Blink 4/16 nonblank; at least two
  false matches on visual review. After box/gradient fixes: 16/16 same-
  engine nonblank pairs. Chrome 16/16. Static subset only; cross-engine
  typography and geometry differ. See tools/wpt/results and README.
- 8 parser/layout/URL tests including bounded malformed inputs, 10 GUI
  transitions, 6 local script checks, 8 media preview tests, 4 local video
  controls tests, GL texture/readback and cache checks. These are separate
  smoke tests and not WPT.
- Linux C browser compatibility UA follows the measured Chrome 156 Linux
  profile. 15 outgoing HTTP check points (five isolated scenarios ×
  redirect, HTML and CSS) plus five local navigator values; all matched.
  Save/Cancel/Reset and CR/LF/oversize rejection checked on :100. 1.865 s
  final verification. Browser readiness estimate **9/100**.
- Most recent public YouTube smoke: HTTP 200, title YouTube, 434 nodes, 157
  CSS rules, no image or link in the rendered output, 473.62 ms for this
  static request. This is not interactive support or media playback.
- WTDLA exposes 32 CPUs. Use up to 30 jobs for file-mode correctness but
  never conflate parallel capture timing with browser performance. On the
  shared system inspect idle capacity before profiling. tests/measure.sh
  samples only the selected process, not its children. tools/wpt/run.py
  includes group sampling and hashes. Runtime outputs under tmp/ are ignored.

## 09:45 UTC checkpoint · 11/100

- Added rendered form controls, native editing overlays, focus navigation, GET
  query serialization, same-origin validation and a user-triggered HTML video
  control for trusted local/loopback tests. Four control/source unit groups
  passed normally and with ASan/UBSan (leak detector disabled). 11 GTK states,
  exactly five loopback requests in 2.558 s including a 1 s advancing player.
  Disabled/password controls and external submissions are not silently sent.
- Local video and bytes: seven playback tests, two audio path tests with dummy
  SDL at 24 kHz, both regular and sanitizer builds. Defaults to muted.
- Binary e5767665… remained 42/42 in selected WPT and 16/16 in selected Blink
  file pairs, 0.347 s / 0.248 s parallel capture only. Not an end-user speed test.
- Missing: production-grade renderer isolation; most of the scripted DOM and
  network stack; remote media and adaptive streaming; physical capture,
  cross-platform builds, and daily website functionality.

## 09:50 UTC checkpoint · 12/100

- Record this tab saves the engine's own page to a private video-only WebM.
  Three synthetic recordings decoded correctly: red-to-blue scroll, automatic
  tab-switch stop and clean app-close finalization. No OS desktop capture,
  microphone or real camera. Initial record tests 3.273 s.
- Incremental make -j30 test-build: 1.692 s; local make smoke: 30.052 s and
  160.8 MiB sampled peak process-tree PSS at 1 s cadence. This covers the
  test harness and subprocesses; it is not browser idle use.
- tools/perf/linux-static.json: 26 identical 800×600 geometry-only images.
  Cold command exit studies are not daily browsing measurements. Chrome
  creates a fresh complete profile for each command, unlike Lilt's CLI.

## Next priorities

1. Continue browser interaction and HTML media from controlled fixtures.
   Network scripts need a hardened, reviewed isolation boundary and a much
   richer DOM/event model before enabling them; do not merely flip a flag.
2. Verify before expanding selected WPT/Blink samples. Compare real performance
   only after equivalent content and process lifecycles are established.
3. Add page-facing media permissions and synthetic tests before testing real
   device paths. Never enable real input in automated tests.
4. Run native macOS when connected and repeat Linux on every change. Android
   and daily-site workflows remain open. Do not mistake HTTP status or basic
   static equality for YouTube, security or standards parity.

