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

## 10:13 UTC · 15/100 (1bef94f)

- The current preview on :100 is managed **only** by tools/preview.py. Do not
  run pkill or capture a shared display. After an important verified change,
  restart the marked instance and verify mapped status plus the three entries
  in tmp/preview/lilt.log. Preview sites in order: YouTube, ChatGPT, Google.
  Remote scripts are disabled. A title or HTTP 200 is not site success.
- ecca593: implied html/head/body plus empty-block margin collapse; 42/42
  static WPT and 16/16 Blink, seven changed and matching dynamic pairs of
  22, two script errors. Chrome is 22/22 raw, 19 changed. First-letter cases
  do not demonstrate correct initial pseudo-element styling. Smoke 34.657 s.
- 1bef94f: byte-only decoder, 24 fps inline click play/pause, seek, hidden-tab
  pause, Shift+click pop-out. 2.283 s build, 3.920 s GTK test, 40.798 s full
  smoke. 18 GTK states, seven loopback requests, red/blue/green frame checks.
- evidence/index.md and timeline.json are based on Git record timestamps and
  reviewed safe captures. Only promote three independent app-window captures
  for each real site workflow after the actual requested behavior is observed.
  Start = 2026-12-14 09:02:07 UTC. All three unpassed. The public Google form
  submitted a benign query, then displayed a redirect prompt. Do not present
  the prompt as results or preserve session-bearing addresses in public docs.
- C application only. Third-party standalone QuickJS used only in an opt-in
  local worker with seccomp; no page access to prompt actions or devices.
  Media code in media/ uses internal bounded input and restricted FFmpeg CLI.
  Browser tests use external automation only, never an embedded web engine.

## 10:26 UTC · 18/100

- cf0ded4 + e9d9d6c: inline CSSOM, element attributes, generated content and
  initial one-shot geometry for local scripts. Tests 11 then 17 changed matches.
  d03fb85 added media portability checks, still not a macOS runtime test.
- 0f0c4fa: wider 129-case static WPT CSS sample initially 63 nominal matches;
  visual audit flagged six. e9d9d6c increased nominal count to 68, 686b2f0 to
  89 after text and selector work. Chrome 123. Never count exact own-engine
  test/ref equality as cross-engine visual fidelity.
- 74d8a40: CSS layer order including important declarations, bounded screen
  media queries, style element media mutation and first-child margin changes.
  19/22 controlled dynamic matches, 22/22 raw. Like Chrome on this subset,
  three are inconclusive because output also matches with scripts disabled.
  No script errors in this sample. Wider sample unchanged 89/129. Selected
  static 42/42 and Blink 16/16. 2.967 s build, 1.693 s core check, 34.797 s
  smoke on isolated X, 214.7 MiB sampled peak PSS across harness processes.
  Raw reports: tools/{dynamic,wpt-wide}/results/f3bacf5dc5.json.
- Do not generalize these counts to WPT, YouTube, or Chrome-level readiness.
  Example independent wide recheck:
      cd tools/wpt-wide
      LILT_JOBS=30 /usr/bin/python3 run.py lilt --binary ../../build/lilt

## 10:49 UTC · 22/100

- ac3495a 19/100: bounded CSS color parsing and conversion (Display P3,
  Lab/LCH, OKLab/OKLCH, HWB, color-mix, contrast-color), group opacity and
  variable precedence. 2.392 s build, 35.187 s smoke. Wider WPT 101/129 vs
  Chrome 123/129. Of 100 shared raw matches just 2 whole-page captures are
  identical pixel by pixel against Chrome; type and box differences remain,
  including stretched inline-table, missing small caps and flex alignment.
- 89aca64 20/100: rendered-text Find, explicit Ctrl+K query, history scroll,
  cancellable same-origin refresh. 3.287 s build, 6.247 s controls, 35.145 s
  smoke. A real Google query reached the site's JavaScript requirement, **not**
  a results page. Do not publish any intermediate query URLs.
- 77c8e48 21/100: M or speaker toggles default-muted inline sound. Tested
  bounded synthetic A/V via SDL dummy only. Legacy and modern DOM events,
  class lists and promise microtasks. Smoke 46.660 s. See tools/wpt-dom/ for
  the 31-file, 123-subtest synchronous DOM benchmark. First event/token
  checkpoint 42 strict passes (Chrome 120). All website milestones pending.
- ce2bf66 22/100: scoped DOM matching, relational selectors, namespaces,
  positional and attribute matching. Tests against original local fixtures:
  54 bridge checks. Independent synchronous adapter 108/123 strict vs Chrome
  120, 13 unsupported, two inconclusive. Selector 61/61, attributes 8/8, token
  lists 14/14, events 25/40. File tools/wpt-dom/results/6a3b039ec6.json.
  2.240 s script build, 4.437 s focused checks, 39.235 s private-X smoke,
  218.2 MiB peak sampled harness PSS. 19 states/10 requests. 42 + 16 static
  matching pairs, 101/129 wide, 19 controlled + 3 unchanged dynamic.
  Preview PID 2540897 on :100 with three public shell titles, scripts off.
- Preview is now a shared display; use a new private Xvfb for interaction
  tests. Never capture the desktop. Use only safe Lilt window IDs and verify
  the process owner before any capture. Record real website firsts only in
  evidence/firsts.json as described in evidence/index.md.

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
