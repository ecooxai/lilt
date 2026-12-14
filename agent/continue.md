# Lilt handoff · 2026-12-14 UTC

Primary checkout ~/project/lilt (symlink under ~/repos), branch
gpt-6.3-astra/lilt. C11 only, no embedded web engine. No remote push.
Read AGENTS.md, inspect git status and worktrees first; preserve other work.
The user's daily browser target is at least 99/100 relative to Chromium at
100. This record is a development checkpoint, **not completion**.

## Verified

- 19:40 UTC · 51701ba desktop promotion **68/100**. Script lifecycle
  matches the 35 selected WPT cases in both VMs and Chrome, not all WPT.
  The 37-stage gate had no monitor flags. Preview on :100 uses V8,
  switched on only for explicitly authorized execution contexts.
  [Gate](../evidence/standards/script72b.json).
- 19:41 UTC · a6acbe0: watch/search retested once, anonymously, in the
  disconnected QuickJS observer. Both still first fail at script 7,
  undefined receiver for .prototype. No proven page result, absolutely
  no claim of video playback. Keep existing bounds and no V8 retry.
  [Diagnostic](../evidence/diagnostics/20261214-isolated-entry/script72-quickjs.json).

- 19:08 UTC · 5bada27 primary desktop promotion **68/100**.
  Desktop defaults to the V8 worker with QuickJS selectable. A fresh
  mapped display :100 launch showed the three requested tabs in order,
  scripts off. The 20 mixed cohort reports retain raw IDs, not full WPT.
  [Functional gate](../evidence/standards/dual71.json).
- The opt-in V8 watch-page path did **not** return a usable result.
  No retry after the separate high-volume synthetic check also lacked
  a validated V8 result. Preserve limits and do not investigate site
  failure as a crash reproducer. Isolated QuickJS produced no actual
  playback or proven search result.

- 18:55 UTC, V8 workstream through cae5d22 (integrates primary 834558a).
  The dual package (`make browser`) defaults to V8; Settings also offers
  the existing QuickJS backend, not a new independent JS interpreter.
  [Build and limits](../docs/javascript-engines.md), [paired checks](../evidence/standards/v8-cae5d22.json).
  On WTDLA Linux x86-64, 937 selected case outcomes plus 76 auxiliary
  checks agreed between workers; shared failures are not passes. V8
  exercised 620 private network cases, two GTK media paths and both
  engines returned identical PNGs for nine synthetic WebGPU frames.
  Input permissions and ordinary-site script policy did not change.
  The main checkout owns :100 refresh and any later live-site experiments.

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

- 6a3f017 23/100: detached trees, HTML documents and clones, supporting
  120/123 strict passes on selected synchronous DOM assertions (the same 120
  Chrome also passes). 63 bridge checks, private smoke 42.844 s. Report
  tools/wpt-dom/results/d867d8deaf.json. Not the complete official harness.
- dd88165 25/100: isolated local interaction event loop. 11 GTK states,
  queued clicks, keyboard activation, worker timeout and navigation recovery.
  46.447 s smoke. Three original safe examples in evidence/visuals/.
- 10152d7 26/100: local-only camera/audio file preview in Settings, not
  webpage getUserMedia. Five GTK tests, alternate synthetic formats, safety
  checks; build 2.860 s, smoke 59.019 s, 215.7 MiB sampled harness peak PSS.
- c120bbf 27/100: shared HTML/CSS table grids, typography and logical-size
  improvements. 19 C tests. Wide CSS 124/129 self-matches vs Chrome 123,
  with 119 jointly matched, 4 Chrome-only, 5 Lilt-only (not extra confirmed
  passes), 1 neither and 2 pixel-identical across engines. Build 4.020 s,
  smoke 48.242 s, 215.9 MiB sampled peak. See 4601ce0ff4 in tools/wpt-wide.
- 8b4f2a6 28/100: first Flex layout. Static sample 22→33 nonuniform pairs
  (11→8 visibly suspect after revised review). 20 C checks. 3.764 s build, 60.584 s smoke,
  220.3 MiB sampled peak. Three visual regressions found by review.
- 223350b 29/100: HTML MP4/WebM sandboxed decoder on verified Linux
  build. 3.880 s build, 58.669 s smoke, 228.0 MiB sampled peak. Actual
  workers ~29 MiB each with seccomp active and no-new-privileges. Compatible
  distro headers verified in ignored tmp/; see media/decoder/README.md.
  Existing direct-file player is distinct. Remote network video still off.
- 6d9f978 30/100: structural nth-child/nth-of-type selectors, safe overflow
  and automatic flex minimum sizes. 21 C tests, build 5.454 s, smoke 59.608 s,
  219.0 MiB sampled peak. Flexbox restored 51/100 nonuniform matches (Chrome
  98/100), not equivalent to a full visual pass; review needed.
- 645c376 31/100: opt-in local form input/change with native controls
  and constrained local sibling classic scripts. 68 script bridge checks,
  20 private GTK states including Reading room search, select, checkbox,
  textarea, pin and clean reload. Build 3.193 s, smoke 64.070 s, sampled
  harness PSS 221.0 MiB. Static WPT 42/42, Blink 16/16, dynamic 19/22 with a
  control, wide 124/129 raw (119 jointly), synchronous DOM 120/123 unchanged.
  See docs/REMOTE_JS_GATES.md before any proposal to enable remote scripts.
  Preview remains script-disabled on the public sites; three pages returned
  HTTP 200 at startup. This is **not** YouTube playback, successful Google
  results or a ChatGPT exchange. All three firsts remain pending.

- c57ec00 32/100: bounded foreground timers, frame callbacks and microtasks,
  23 GTK states, 73 script checks. Build 2.293 s, smoke 51.456 s, 221.2 MiB
  sampled PSS. Flexbox visual audit corrected earlier #12 flag (8 not 9
  visibly wrong), and confirmed 51 matches less 6 obvious issues. #51 failed.
- bede2b9 32/100: tests/monitor.py logs baseline and final RAM, disk free,
  artifact delta, rusage child CPU and Linux block writes, approximate 1 s
  tree PSS/RSS/CPU/I/O, host idle and alerts. Use it around every test and
  build. Inspect flags, especially saturation and sustained growth, before
  repeating. Available bytes in project/OS tmp are shared across jobs.
- 7ffb207 34/100: virtual synthetic inputs with separate grants to a single
  trusted local file page only. Demo: ./build/lilt --enable-local-scripts
  examples/input-lab.html; see README for the two explicit user steps. 39 GTK
  states, 78 script checks, 4 native policy tests, 21 C checks. No remote,
  hardware or file-based capture grants. Build 5.050 s; smoke 53.343 s,
  50.1% CPU (one CPU=100%), 221.8 MiB peak sampled smoke PSS, 29.20 MiB
  block writes, +1.00 MiB project files, zero alerts. Fixed the #51 specified
  table width regression without losing any other flex matches: 52 matching,
  45 failing, 3 uniform on the 100-example screen. Other samples unchanged.

- 8edd2ea 35/100: normalized HTTP(S) or opaque per-document origins with
  worker generation checking. Test-only loader for two synthetic loopback
  origins: 96 HTTP/TLS trials plus production controls. 22 C and 79 script
  checks. Build 2.454 s, smoke 55.343 s, 221.7 MiB sampled PSS, 29.95 MiB
  writes, +0.97 MiB artifact growth; no alerts.
- 872ea7b 36/100: browser URL normalization and on-wire path/query spelling;
  all 70 selected WPT origins and 70 hrefs now match expectations (previously
  47 hrefs). See tools/wpt-origin. Test-only credential-free fetch broker,
  synthetic script loading, 144 HTTP/TLS documents and two production controls.
  80 script checks; selected rendering and DOM counts unchanged. Incremental
  gate build 1.963 s, smoke 54.335 s, 28.64 CPU s, 221.8 MiB peak sampled
  PSS, 31.23 MiB writes, +0.99 MiB project files. Zero flags. Preview refreshed
  on :100 with three static site titles and zero scripts.

- 20cb32b 37/100: C worker gained live URL query binding, UTF-8 codecs,
  string FormData and DOMException branding. Pinned WPT query cohort 0 to
  71 to 95/98 strict with three inconclusive. 73/73 standalone. Chrome
  passed 96 raw, 95 with positive assertions. 109 script checks. Build
  6.785 s, smoke 56.890 s, 31.07 CPU s, 221.9 MiB peak sampled PSS,
  28.62 MiB writes and +0.98 MiB project files; no flags.
- 934c6b1 39/100: local MediaSource, one muxed buffer, 64 nonempty copies
  and 4 MiB. GTK CPU readback saw #fd0000 at 250 ms then #0000fe at
  1.292 s in both generated formats. Separate HTTP/TLS synthetic broker
  verified exact reconstructed bytes without decoding public input.
  Build 9.049 s, smoke 61.488 s, 32.84 CPU s, 221.9 MiB peak sampled PSS,
  31.05 MiB writes and +1.21 MiB artifacts; no alerts. Additional visual
  gate 3.738 s on private Xvfb. Selected rendering, URL and synchronous
  DOM checks unchanged; preview refreshed with three static titles only.
- f5202ad 40/100: Decoded clocks and player control.
  13 GTK states with JS play/pause, events, promises, time, seek, mute and
  cleanup. Build 9.434 s, smoke 63.539 s, 34.18 CPU s, sampled tree PSS 216.4
  MiB, 28.18 MiB writes, +3.53 MiB files, no flags. Separate public Big Buck
  Bunny watch and search diagnostics failed: HTTP 200, no playable video or
  usable results. See diagnostics/20261214-youtube/review.json.
- 3c223db 41/100: Separate bounded video and audio SourceBuffers.
  26 GTK states for combined and dual MP4/WebM buffers. 164 private script
  documents plus two production controls, matching packet hashes, audio checks
  and sanitizer run. Join after endOfStream only. Build 9.534 s; full smoke
  74.336 s, 40.73 CPU s, sampled tree PSS 222.0 MiB, 32.98 MiB writes, +5.31
  MiB files, no flags.
- 2fa45b1 42/100: Incremental text decoders and binary views.
  DataView bounds, UTF-16LE/BE, Big5, Windows-1252 and x-user-defined.
  Selected encoding WPT 54→69/72 strictly shared, 72/72 normal returns; three
  Chrome BOM reset failures inconclusive. See
  tools/wpt-utf8/results/a166c98c.json. 122 bridge checks. Build 7.986 s;
  smoke 73.384 s, 39.01 CPU s, 217.37 MiB sampled peak PSS, 32.91 MiB writes,
  +2.03 MiB files, no alerts.
- 411042d 43/100: Isolated end-to-end HTTPS media and offset-aware timing.
  Synthetic TLS only: 20 requests, 16 audio/video pieces, 13 player states and
  5 frame checks on two loopback origins (5.258 s). Ten offset timelines, 50
  seeks, +250 ms shifted 6,000 PCM samples and −125 ms moved video three
  frames. Build 2.853 s, smoke 85.738 s, 47.67 CPU s, 216.2 MiB sampled peak
  PSS, 36.07 MiB writes, +5.70 MiB files, no alerts. No public JavaScript.
- fb95c6f 44/100: Headers, Response, Blob and bounded readable bytes.
  Selected Response/Body WPT 0→68/69, Chrome 68/69; matching failure on empty
  multipart FormData as text. See tools/wpt-body/results/946ad1a5.json. 137
  bridge checks, 172 private network pages plus two production controls.
  Build 9.777 s, full smoke 83.728 s, 45.06 CPU s, peak sampled PSS 261.5
  MiB, 34.24 MiB writes, +2.01 MiB artifacts, no alerts. Restored three-tab
  WTDLA :100 preview after restart. No remote script support.
- 6c59cea 45/100: Document-scoped action requests in the private test browser.
  WebM page click fetched eight track parts; MP4 fetched at initial load.
  Two-tab HTTPS scenario verified separate identities, eight plus two
  replies, quota, in-flight cancellation and no late updates after
  navigation. Build 10.927 s with 2.174 s test rebuild. Smoke 85.830 s, 45.50
  CPU s, sampled peak PSS 244.7 MiB, 36.75 MiB writes, +2.84 MiB files, no
  alerts. Remains a loopback-only, synthetic, fully buffered fixture.
- 60714c7 45/100: Incremental confined decoder stage.
  Linux muxed MP4 and WebM emitted painted frames and dummy PCM before the
  last append. Six normal groups (2.224 s) and six host ASan+UBSan groups
  (3.013 s); instrumented sampled PSS 53.4 MiB, writes 3.27 MiB, files +0.83
  MiB; no alerts. Independent stage, not a browser playback success.
- 4fa4fe7 46/100: Default stream controllers and response consumption.
  Reader requests, queued JS objects, pull backpressure, cancel, error
  identity and byte assembly. 157 bridge cases. Selected upstream streams
  7→57/66 strict; Lilt 66 non-throwing, Chrome 65, omit eight tests with no
  assertions and one Chrome failure. See
  tools/wpt-stream/results/93d02ab6.json. Build 9.476 s; full smoke 88.427 s,
  46.97 CPU s, sampled PSS 247.5 MiB, 35.92 MiB writes, +2.62 MiB artifacts,
  no alerts.
- adc7176 47/100: First pre-EOF frames on private HTTPS and normal desktop files.
  Single multiplexed SourceBuffer: visible red after one piece, blue after
  three of four. Stalled presentation clocks held at 521/506 ms for MP4/WebM.
  Native clicks on local generated HTML with the ordinary Lilt binary checked
  window pixels, title timestamps, and endings at 2021/2006 ms. No adaptive
  playback, pre-seal audio, or public script. Fixed light native button
  contrast without changing display:contents text inheritance. Build 4.076 s;
  smoke 109.178 s, 54.93 CPU s, peak sampled PSS 247.46 MiB, 40.12 MiB
  writes, +3.18 MiB artifacts, no flags. Wide 124/129 and joint 119 restored.
- 64826f3 48/100: Request, Abort and live body clones.
  Lilt and Chrome 182/183 raw on 12 pinned local Request scripts, including
  169 proven with positive assertions. Excluded 13 no-throw cases; both fail
  the upstream empty FormData assertion. Five extra cache options registered
  only by Lilt are outside the pair. Cancellable private GETs and stream
  transfer, not web-site networking. 117.43s smoke, 64.08 CPU-s, 250 MiB
  sampled PSS, 41.09 MiB writes, +3.90 MiB artifacts. Public JavaScript still
  off.
- edeaeb4 49/100: Progressive playback of independent SourceBuffers.
  Two-track MP4 and WebM opened before the last byte. Real local pointer
  tests and 20 controlled HTTPS requests checked four visible frames, two
  stalls and two endings. PCM consumed by a clocked in-memory sink only:
  48,640 and 48,000 samples. Smoke 133.98s, 70.58 CPU-s, 247.5 MiB sampled
  PSS, 43.75 MiB writes, +6.07 MiB artifacts. Prior standards subsets held.
  No public streaming.
- 0cf072e 50/100: Preauthorized ES modules and script timing.
  27/27 project module traces matched Chrome versus 0/27 before. Not official
  WPT. Three controls, 196 script checks, 220 private-origin documents and
  unchanged WPT cohorts. 136.38s smoke, 73.23 CPU-s, 245.6 MiB sampled PSS,
  42.89 MiB writes, +13.96 MiB artifacts. Local opt-in and private fixtures
  only; no arbitrary network imports.
- cdfdf58 50/100: Cross-origin GET checks on paired fixtures.
  84 new private CORS cases brought isolated script documents to 304.
  Credential-free GET follows only approved redirect origins and rejects
  missing, duplicate or malformed grants and disallowed CSP. Selected
  pre-existing WPT gates unchanged. Custom module sample: 27/27 trace matches
  vs Chrome. Public scripts remain off.
- 2a3dcf8 51/100: Pre-EOF seeking and replay.
  Real pointer tests in the ordinary desktop app and private GTK broker
  passed on synthetic MP4 and WebM with both split and muxed inputs. Held
  frame during unbuffered seek, 1250 ms landing, paused rewind to 250 ms, end
  and replay, 199 script bridge cases. App-window evidence recorded, no live
  site claim.
- c456a8e 52/100: Document visibility and cancellation.
  Foreground, hidden loads, native minimize-handler, animation pause/resume
  and rapid tab changes exercised. Added signal composition, timed abort,
  listener teardown. Pinned WPT AbortSignal sample advanced from 17 to 39
  positive assertions out of 40, matching Chrome; one test has no assertion.
  213 bridge cases; unchanged public script policy.
- 354eb9e 52/100: Recover script exceptions and show a per-page console.
  Errors from listeners, microtasks, timers and classic scripts no longer
  stop unrelated callbacks. Bounded text-only Ctrl+Shift+J panel. 230
  trusted-local bridge checks, tab and console lifecycle, 304 private network
  documents and full regression gate passed. Monitored smoke: 184.485 s wall,
  92.482 s child CPU, 245.85 MiB sampled peak PSS, 47.855 MiB writes, +3.86
  MiB artifacts, no flags. Public JavaScript remains disabled.
- 224a04e 53/100: Bind interpreter replies to the document and action.
  Each reply now carries a checked document ID, step, type and byte count. A
  five-node example transfers 42,321 + 41,232 bytes instead of two whole
  records. Private tests deny eval string compilation in classic and module
  programs, preserve approved code and decline incomplete parses. 234 bridge
  checks, 336 controlled HTTP/TLS documents. Linux smoke 181.585 s wall,
  87.081 child CPU s, 237.39 MiB peak sampled PSS, 51.52 MiB writes, +3.992
  MiB artifacts. No alerts. Public JavaScript remains disabled.
- 872334e 54/100: Coded media ranges before EOF and cancellable network batches.
  Fragmented MP4 and WebM support now includes immutable SourceBuffer and
  video ranges for muxed and split data. 9 timeline groups and 3,878 partial
  prefixes also under ASan/UBSan. Browser tests use the fixture's first video
  timestamp instead of assuming zero: WebM starts at 7 ms. 236 bridge checks,
  364 controlled HTTP/TLS documents. Selected offline media WPT 47/64 strict
  vs Chrome 64; custom empty ranges 16/48. Monitored smoke 182.885 s wall,
  88.535 CPU s, 250.42 MiB peak sampled PSS, 49.801 MiB writes and +5.51 MiB
  artifacts. No alerts. No public-site result.
- 79b4d68 54/100: Played ranges, HTML media interfaces and bounded parallel gates.
  57/64 strict WPT media vs Chrome 64, separate 48/48 empty ranges; played
  history skips seeks and stalls. AAC-LC/MP4 and Opus/WebM fixture proofs
  both sealed and progressive. Vorbis incremental decode proof private only.
  Required explicit codecs, then corrected two private fixture declarations.
  239 bridge and 364 private documents. Parallel smoke 44.835 s wall, 95.126
  CPU s, 489.64 MiB peak sampled PSS, 53.027 MiB writes, +4.626 MiB
  artifacts; no alerts. Not a browsing speed comparison or a public playback
  result.
- fdcfa66 55/100: Document resource policy across navigation, style and media.
  40 synthetic origin-policy cases and 364 HTTP/TLS script documents, 239
  bridge. WPT selected media 57/64; 48/48 separate empty ranges. Monitored
  full smoke 45.048 s wall, CPU 95.597 s, peak PSS 503.8 MiB, 51.574 MiB
  writes and +4.627 MiB artifacts. No alerts. Production remains static-only
  for public JS.
- 412d485 55/100: Aggregate-only watch and search readiness audit.
  Initial public watch HTML had 47 script tags in recognized runnable types
  (40 inline, 1,421,920 bytes; 7 same-origin sources). Search had 39 (32
  inline, 1,211,786 bytes; 7 same-origin sources). Neither response contained
  a static video tag. No script loads, no public runtime milestone. 45.535 s
  smoke, CPU 96.27 s, peak sampled PSS 486.67 MiB, writes 53.051 MiB, growth
  +4.669 MiB; no alerts. See
  evidence/diagnostics/20261214-youtube/readiness-a08a109b.json.
- 902bac3 56/100: Controlled HTTPS bootstrap creates the playback button.
  Both nonce and hash variants started SRI-bound JavaScript and advanced
  synthetic frames under a live click. Captures in
  evidence/diagnostics/20261214-bootstrap/. 400 private HTTP/TLS trial
  documents, 40 policy checks; independent Lilt HTTP 20/20 and file/meta
  24/24 both engines (project checks). Full smoke 45.634s wall, 95.693s CPU,
  491.77 MiB sampled peak PSS, 52.738 MiB writes, artifacts +4.628 MiB. No
  public site script execution or success.
- de8c29d 56/100: Stream exact-size source bundles into the bounded C helper.
  CLI plus controlled HTTP/TLS fixtures exercised generated 47- and
  39-program sets matching watch/search inline sizes, with ordered sibling
  loads. Overflow refused without partial execution; worker frame capacity
  1,402,944 B versus previous ~1.5 MiB. 412 private HTTP/TLS trial documents.
  Smoke wall 45.734s CPU 97.518s sampled peak PSS 494.02 MiB writes 55.328
  MiB artifacts +4.629 MiB. Synthetic byte-count projections only: no
  external app code or site playback.
- 9029fb0 57/100: JavaScript creates the actual connected video element.
  No static media or button markup. Private HTTPS GTK confirmed MP4 + WebM
  generated players selected by frame-local identity, metadata reflection,
  decoy omitted, 16 media parts, five decoded-frame checks. Four generated
  local single/dual-track CLI cases. Smoke wall 45.885s CPU 97.967s sampled
  peak PSS 498.88 MiB writes 54.77 MiB artifacts +4.712 MiB. No public site
  claimed.
- bf1c2c4 57/100: Runtime script loading in isolated HTTPS app tests.
  The generated WebM controller was acquired at runtime through the
  script-only broker, validated against SRI, then handled a real private
  click. 468 private HTTP/TLS documents including 14 new cases per origin;
  production script permission remains unchanged. Smoke wall 45.785s CPU
  99.024s sampled PSS peak 465.09 MiB writes 55.965 MiB artifacts +4.631 MiB.
  This remains bounded batch execution, not public site support.
- bcd84b6 58/100: Progressive Vorbis playback and seeking.
  A synthetic two-mode Vorbis stream paired with native WebM video passed
  private HTTPS and GTK verification: 20 requests, 16 pieces, four visible
  pre-EOF frames, two holds and two endings. The timed dummy speaker ended on
  48,480 samples. The 9.005s GTK probe was part of a monitored 48.435s smoke
  pass (114.773 CPU s, sampled peak PSS 495.3 MiB, writes 58.629 MiB,
  artifacts +5.24 MiB). Not real YouTube, hardware audio or whole-browser
  performance.
- 1d68af0 58/100: Deadline and revocation across entire script turns.
  All four worker modes emitted a pre-input ready marker under active Linux
  filters. The host cancels the whole script and broker turn, including
  in-flight reads, charges failed transfers and clears an idle worker’s
  synthetic badge and video frame on exit. 480 private documents with
  production controls passed; slow aggregate GETs canceled at about 2.50s
  without publishing a title. Smoke: 47.987s wall, 113.458 CPU s, 487.17 MiB
  peak sampled PSS, 60.691 MiB writes, 6.337 MiB net new artifacts. No
  real-site result.
- 0497c9a 58/100: Isolated network markup and image decoding.
  Linux process isolation now accepts the document or raster payload only
  after the corresponding bounded C helper reports ready. Six ordinary
  loopback HTML/local render pairs matched; four PNG/JPEG fixtures matched
  exact independent RGBA values. Oversize media and missing workers fail
  closed. Local build 4.583 s, markup 2.027 s, raster 1.092 s; first pass
  only. Broad promotion deferred under shared CPU contention.
- 32b76d9 59/100: Permission lifetimes, ordered script loading and HD controller.
  Three tabs on :100; production scripts still off for public origins. 536
  isolated trial documents verified, including synthetic only camera and
  microphone status/revocation and insertion-time script metadata. Private
  policy HTTP 20/20, file 24/24 both engines. HD controller only: all 144
  distinct VP9 pictures and 144000 Opus timed samples, 4 seeks in a 6s local
  clip. The previous GTK adapter still caps its output. Full smoke 48.736s,
  121.418 CPU-s, sampled PSS 479.23 MiB, +5.245 MiB artifacts, no flags.
  Paired ID report evidence/standards/fifo46.json: wide 119 common, 4
  Chrome-only, 5 Lilt-only, 1 neither; media 57 common, 7 Chrome-only. No
  recorded case timeout; not a whole-WPT result.
- cac5d71 60/100: Private HTTPS VP9/Opus byte windows through a 720p GTK player.
  18 same-origin 206 ranges, 1,146,566 bytes, 3 append batches, 6s of
  synthetic VP9/Opus. Mapped GTK states were sampled at decoder positions
  .387/2.715/4.651s. Pause, 1.473s starvation hold, resume, 144000 timed PCM
  samples at the dummy sink, origin teardown. Changed ETag refused before
  sixth append. 568 private cases. Full smoke 49.385s, 133.493 CPU-s, sampled
  PSS 510.62 MiB, +5.257 MiB artifacts and 64.023 MiB writes, no flags.
  Matched evidence/standards/hd48.json: no recorded timeouts; 57 common/7
  Chrome-only media checks. Not a public site or complete WPT.
- f611db4 60/100: Navigation-owned sessions and visible-only synthetic input.
  One TLS session per page and its resources, cumulative transfer deadline.
  The private loopback integration accounted for 16 requests across two
  origins, unsupported MIME, a 320ms slow-body deadline, pre-parse
  cancellation, a slow stylesheet replaced without stale UI, sibling
  stability and fresh scripts, CSS, PNG and video posters. Input revoked on
  switch/minimize. Linux smoke 52.236s, 147.501 CPU-s, peak sampled PSS
  571.91 MiB, +5.258 MiB artifacts and 68.703 MiB writes, no flags. Paired
  evidence/standards/nav49.json and three static tabs, no public script
  execution.
- 7ac17ca 60/100: Disposable observer for pinned synthetic HTTPS transcripts.
  Two independent 22/22 observer runs. 47/39 generated programs at
  representative byte lengths changed title, text, class and structure; no
  external source. Denied file/device/socket, no environment, clean FD pair,
  validators, catalog misses, 3s watchdog, cancellation and restart. Marker
  counts only, no graphics. 5.833s build. Repeats 3.378s each, 20.69/20.43
  MiB sampled peak PSS, 26540/25992 KiB child maximum RSS, .016/.004 MiB
  writes; no flags. evidence/standards/observer50.json. No shipping changes,
  :100 stays f611db4.
- 1f492e8 60/100: Private HTTPS acquisition to a fresh confined observer.
  17/17 predeclared loopback TLS cases (2 exact approved transfers, 15
  zero-output dismissals) and 25/25 direct observer probes, repeated under
  optimized Python; both run variants recorded in
  evidence/standards/broker51.json. No production changes, network JS, paint
  or browser-site milestone.
- f8372e4 61/100: DOM mutation microtasks and observable node identity.
  Pinned MutationObserver 0 to 65/65 normal returns: 53 with assertions and
  12 no-throw, matching Chrome. Includes text replacement, subtree removals
  and nested callback checks. 22 local checks and 239 script bridge checks
  plus 568 trial documents. Initial external CPU flag stopped gate; repeated
  after 20s clear, smoke 52.987s, 580.26 MiB sampled PSS, 63.145 MiB writes,
  no flags. Sixteen paired comparisons: evidence/standards/mutation52.json.
  Linux :100 PID 1171723 SHA a8a8b27453f2 confirmed 3 requested HTTP 200
  tabs, no remote scripts.
- 5b805ba 62/100: Autonomous custom elements drive a private WebM component.
  Selected Custom Elements 0 to 41 to 45/45 raw vs Chrome 45/45, both 44
  positive assertions and 1 no-throw. Native Attr identity and namespaces
  plus nested reaction queue. 23 local checks, 239 bridge and 568 trial
  documents. Private GTK HTTPS MP4/WebM: 20 requests, 16 media parts, 13
  states and five verified frames. Captured WebM ready, red (333333 us) and
  blue (1291666 us), dummy audio, not YouTube. Build 17.931s; smoke 45.935s,
  576.39 MiB sampled peak PSS, 62.508 MiB writes, no flags. Seventeen paired
  comparisons: evidence/standards/custom53.json. Linux :100 PID 1212485 SHA
  58632a8e3ea3 confirmed 3 requested HTTP 200 tabs, remote scripts off.
- 0085400 63/100: Inert HTML templates and native component import.
  Selected template WPT 21/21 Lilt and 20/21 Chrome (20 shared positive; one
  inert-owner document class difference), 16/16 independent controls each. 14
  additional local checks. Imported the WebM video and real control from
  inert content in the private component fixture. 20 TLS requests, 16 media
  parts, 13 states, five rendered frames, dummy audio, no unused
  scripts/styles/images requested. Smoke 45.536s, 572.58 MiB peak sampled
  PSS, 62.31 MiB writes, clean monitoring. Paired:
  evidence/standards/template54.json. Preview :100 mapped, three tabs HTTP
  200 / no page code.
- b604c48 64/100: Scoped Shadow DOM, assigned controls and composed events.
  Selected Shadow DOM WPT 42/42 on both engines, all 12/12 independent
  project controls, 20 local cases and five exact full-frame RGB projections.
  Includes mixed text sibling order, slot-change coalescing, manual
  distribution and retargeting. Private HTTPS WebM ran in a custom element
  with the video under a shadow root and control in a light slot; 16 media
  parts, 13 states, 5 rendered frames, dummy audio. 19 paired reports:
  evidence/standards/shadow55.json. Build 22.48s; smoke 48.23s, 576.31 MiB
  PSS peak sampled, 66.44 MiB writes, no flags. Preview :100 mapped; three
  HTTP 200 tabs / remote scripts disabled.
- 43c5d17 64/100: Synthetic player under public-sized workload; public retest still empty.
  On the private GTK fixture, 40 inline sources (1,421,920 bytes), seven SRI
  sources and a runtime controller completed 27 HTTPS requests, 16 media
  parts, 13 states and five verified frames. Three synthetic-only 1,120×780
  images at 0, 291,666 and 1,291,666 μs in
  evidence/diagnostics/20261214-scaled-components/. The normal b604c48 CLI on
  Xvfb loaded the two public Big Buck Bunny pages but no Play button, usable
  search control, stream or result links. Search field was 1106×0; playhead
  stayed zero. Separate six failed diagnostics in
  evidence/diagnostics/20261214-watch-retest/. No public JS or playback
  claim.
- 6159b95 65/100: First isolated public inline execution, not a player.
  At 17:42:16.827710 UTC (08:40:09.828 elapsed), a one-shot disconnected Lilt
  realm evaluated forty CSP-approved public watch inline scripts. Search
  evaluated 32 a second later. Two reported errors on each page; no external
  scripts, media, UI or actual search result claim. The first watch mutation
  commit was rejected, while search committed without title or count change.
  14 isolated controls and a 2.429 s live pair passed telemetry limits.
  Evidence: evidence/diagnostics/20261214-isolated-entry/inline.json.
  Production and preview remain scripts-off.
- 5564ba5 65/100: Classify dispatch and validated mutation rejection.
  In isolated watch and search trials, the first type error appeared during
  the sixth dispatch. The watch page tried to create a metadata node that the
  rendering wire did not accept. No arbitrary page data leaves the observer.
  Evidence: evidence/diagnostics/20261214-isolated-entry/dispatch.json.
- aa91690 65/100: Commit ordinary non-rendered DOM metadata.
  Metadata created by scripts can remain in the live DOM without crossing the
  rendering wire. At 17:47:52 UTC the two isolated public entries committed,
  with two reported errors each. No media or search result was demonstrated.
  Evidence: evidence/diagnostics/20261214-isolated-entry/metadata.json.
- b127219 66/100: First isolated same-origin external JavaScript.
  17:51:46.087151 UTC, 8h49m39.087s elapsed: the bounded anonymous watch
  trial dispatched 46 scripts, including 6 ordinary static HTTPS scripts,
  with 6 errors and 3 changed DOM rows. Search dispatched 36 including 5
  static external, 4 errors and one changed row. The first error remained a
  TypeError at dispatch six. Zero video nodes, media requests, advancing
  frames or demonstrated results. Controls: 15 entry, 9 catalog, manifest and
  stale-input preflight. 4.981 s monitored, 58.2 MiB sampled peak tree PSS,
  no flags. Evidence:
  evidence/diagnostics/20261214-isolated-entry/external.json. No general
  profile or live-site functionality claim.
- 9eb89c2 66/100: Verify desktop metadata and restart the three-tab preview.
  All 19 selected standards comparisons remained at the previous baseline,
  including strict 42/42 shadow, 53/65 directly asserted mutation, and 57/64
  media. The Linux parallel smoke took 46.284 s wall, 126.092 CPU s, 581.49
  MiB peak sampled tree PSS, +5.259 MiB artifact delta. No resource flags.
  Mapped dedicated :100 preview c03b762081d0 with YouTube, ChatGPT and
  Google, each HTTP 200 and scripts off; not evidence of working
  applications. Details: evidence/standards/live61.json.
- 033f221 66/100: Distinguish script authorization and web API errors.
- 1f22d64 66/100: Verify ordinary desktop rendering with no GPU.
- b9c0024 66/100: Observe navigation milestones in the browser runtime.
- a5dae94 66/100: Walk and filter the live DOM.
- baad0b0 66/100: Validate hardware and software Vulkan paths.
- 646ece5 66/100: Retain standards baselines and refresh three-tab preview.
- 0bd8539 66/100: Exercise browser-owned asynchronous XHR and cancellation.
- 00ea67f 67/100: Paint a scripted WebGPU canvas through isolated Vulkan and Cairo.
- c3248c6 67/100: Refine bounded prototype diagnostics.
- f4cafa7 67/100: Share browser interfaces across the DOM prototype chain.
- 834558a 67/100: Exercise the reserved window.parent name.
- d209bf9 67/100: Verify shared DOM changes and refresh the three-tab preview.

- 8e9b545 67/100: Check interface misses with a separate disconnected observer.
- 3b0cd5e 67/100: Maintain traversal cursors during filter mutations.
- f5722d8 67/100: Separate recent constructor misses from earlier reads.
- 6c07ac0 67/100: Integrate selectable standalone V8 and QuickJS packages.
- 633834a 67/100: Compare isolated realms and identify the chosen runtime.
- 5bada27 68/100: Launch the verified dual desktop build on display :100.

- 68e2ae0 68/100: Project admitted script elements into the worker DOM.
- bc2af99 68/100: Freeze script lifecycle checks and a separate native timing trace.
- 61c0d54 68/100: Retain the right script through classic microtask checkpoints.
- 8523c36 68/100: Reduce disk-accounting overhead without skipping artifacts.
- b7c8c31 68/100: Freeze the CSSOM View and media-query baseline.
- 51701ba 68/100: Refresh the dedicated preview after validating script lifecycle.
- a6acbe0 68/100: Recheck the two anonymous YouTube entries in the isolated QuickJS profile.

## Next priorities

1. YouTube first. Anonymous entry/BOM diagnostics are explicitly opt-in,
   in a disconnected namespace. Only an allowlisted HTTPS acquisition
   broker fetches documents and eligible resources. No full application,
   search, Play, network media, or rendered public player yet. Resolve the
   initial browser API faults before widening any transport. Preserve CSP
   and the disposable boundary. No login or access-control bypass.
2. Keep both JS backends covered by equivalent private GTK, WebGPU,
   isolation and paired acceptance. Keep CPU
   startup even with no adapter. GPU fixtures are restricted laboratory
   draw checks, not general WebGPU. WebGL2 follows WebGPU.
3. Track ordinary ChatGPT chat, Google search, TikTok and X after YouTube.
   Preserve UTC/Pacific timestamps plus three safe original Lilt captures
   for each first successful YouTube, ChatGPT and Google workflow.
4. Current regular preview is the dedicated display :100, no remote scripts.
   Never replace it before a monitored clean gate. Test interactions only in
   fresh private displays. Current implementation verified on Linux x86-64;
   Mac runtime remains offline, Android unverified. No public push.
