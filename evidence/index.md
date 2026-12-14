# Lilt · development evidence

Started **2026-12-14 09:02:07 UTC · 01:02:07 PST**. Elapsed columns are hh:mm:ss since the request.
This is an engineering record, not a finished browser. Ratings are subjective estimates against a daily Chromium browser at 100. Earlier scores are reconstructed conservatively from verified capabilities, not original test measurements.

## First verified site milestones

Only a successful interaction qualifies. A page title, status code, shell, local file or synthetic simulation does not count. Failed trials stay out of this gallery.

### YouTube playback · pending

One real video visibly advancing with matching player time on YouTube.

### Google search · pending

Enter a benign query on Google.com and render its actual search results.

### ChatGPT conversation · pending

Send a benign message on ChatGPT.com and visibly receive a genuine reply, without bypassing any sign-in or challenge.

## Engineering checkpoints

Timestamps are exact Git commit records, not claims about first frame or exact test finish. Reports retain their own run times.

| UTC | Pacific | Elapsed | Commit | Estimate | Checkpoint and proof |
|---|---|---|---|---|---|
| 2026-12-14 09:05:31 | 2026-12-14 01:05:31 | 00:03:24 | 14af4797 | 1/100 | **C-only workspace initialized**. New local repository and branch; no browser embedding. |
| 2026-12-14 09:14:12 | 2026-12-14 01:14:12 | 00:12:05 | 9a634756 | 2/100 | **Virtual input studio**. Synthetic blue/dark and silence, bounded Y4M and PCM-WAV previews. Test-only input, no physical capture. |
| 2026-12-14 09:15:47 | 2026-12-14 01:15:47 | 00:13:40 | f881bc6a | 4/100 | **First native browser slice**. DOM, own CSS and layout, Cairo/Pango paint, HTTP(S), tabs and navigation. See initial native preview. |
| 2026-12-14 09:18:51 | 2026-12-14 01:18:51 | 00:16:44 | 9a82afa9 | 5/100 | **Selected basic WPT reftests**. Lilt 33/42 → 42/42; Chrome 156 42/42. Local file mode, same-engine test/reference comparison. [Reports](../tools/wpt/results/). |
| 2026-12-14 09:21:13 | 2026-12-14 01:21:13 | 00:19:06 | af3c318f | 6/100 | **Standalone local video**. Four GTK checks including rendered color, pause, seek/replay and EOF. Video only at this revision. |
| 2026-12-14 09:24:53 | 2026-12-14 01:24:53 | 00:22:46 | 70e13f4f | 6/100 | **Independent Blink cohort**. Early Lilt 4/16 nonblank same-engine matches, only two visually plausible. Chrome 16/16. |
| 2026-12-14 09:25:22 | 2026-12-14 01:25:22 | 00:23:15 | aa80ff14 | 7/100 | **Optional isolated local scripts**. Six inline script checks, process isolation, basic DOM mutation, timeout and no imported JS OS modules. |
| 2026-12-14 09:28:17 | 2026-12-14 01:28:17 | 00:26:10 | 4077e056 | 7/100 | **Inline and gradient layout**. Flow, outlines and two-stop gradient work. Follow-up geometry fixes still required. |
| 2026-12-14 09:29:40 | 2026-12-14 01:29:40 | 00:27:33 | 6a3ae3e0 | 8/100 | **Layout follow-up**. Lilt 42/42 WPT and 16/16 Blink same-engine static nonblank matches. Fonts and gradient positions still differ from Chrome. |
| 2026-12-14 09:32:04 | 2026-12-14 01:32:04 | 00:29:57 | 391d690a | 8/100 | **CPU and GL composition**. Isolated framebuffer readback, 2× scaling, one upload and four cached presentations. Tesla T4 on :0, llvmpipe on :100. CPU page raster retained. |
| 2026-12-14 09:39:13 | 2026-12-14 01:39:13 | 00:37:06 | accbf425 | 9/100 | **Editable Chrome-compatible User-Agent**. 15 real loopback requests, five local navigator scenarios, Save/Cancel/Reset, control-character rejection. Fresh-start Chrome network request event matched navigator. |
| 2026-12-14 09:45:41 | 2026-12-14 01:45:41 | 00:43:34 | 5114d4bb | 10/100 | **Local video with optional muted audio**. 7/7 path and byte playback + 2/2 audio routes, also under ASan/UBSan. SDL dummy sink; hardware sound unverified. |
| 2026-12-14 09:45:48 | 2026-12-14 01:45:48 | 00:43:41 | 7ed84456 | 11/100 | **Forms and HTML video**. Four unit groups and 11 GTK states with five exact loopback requests; advancing one-second playback, no preloading. Not remote streaming. |
| 2026-12-14 09:48:37 | 2026-12-14 01:48:37 | 00:46:30 | 06f23c45 | 11/100 | **Static CPU microbenchmark**. 26 equivalent RGBA outputs. Fresh-command medians 41.35 ms vs 723.53 ms; sampled peak tree PSS 4.44 vs 253.67 MiB. CLI vs a full new Chrome profile, not browsing. [Method](../tools/perf/README.md). |
| 2026-12-14 09:50:47 | 2026-12-14 01:50:47 | 00:48:40 | ba47f0c3 | 12/100 | **Record one browser page**. Three synthetic WebM files decoded. 15-frame red-to-blue scroll, 5-frame tab switch and 4-frame window close; no desktop or audio. |
| 2026-12-14 09:53:33 | 2026-12-14 01:53:33 | 00:51:26 | 02d92269 | 12/100 | **Three-tab startup**. Three independent GTK tabs verified with a local fixture; timestamp is the startup feature commit. This is not a success on any requested web app. |
| 2026-12-14 09:54:35 | 2026-12-14 01:54:35 | 00:52:28 | 76027d67 | 12/100 | **Managed preview**. Private marker + owner, PID and start-time checks, graceful replacement on :100. |
| 2026-12-14 09:58:13 | 2026-12-14 01:58:13 | 00:56:06 | 7150365c | 13/100 | **Local scripted DOM lifecycle**. 17 local checks and 37.148 s integrated smoke pass. Dynamic reftests 2/22 qualifying final matches, not proof of first-letter rendering. Chrome 22 raw, 19 changed vs script-off. [Reports](../tools/dynamic/results/). |
| 2026-12-14 09:58:58 | 2026-12-14 01:58:58 | 00:56:51 | 53744bb1 | 13/100 | **Multiline search activation**. 12 synthetic GTK states and six exact local requests, Ctrl+Enter and UTF-8 form submission verified. Not a Google result. |
| 2026-12-14 10:08:28 | 2026-12-14 02:08:28 | 01:06:21 | e36205c3 | 13/100 | **Independent network dispatch**. HTTP/2 callbacks stay on the navigation worker context, not GTK. Public Google form reached a redirect prompt, not a real results list. |
| 2026-12-14 10:10:05 | 2026-12-14 02:10:05 | 01:07:58 | df9d2cd4 | 13/100 | **Bounded byte-only video decoder**. MP4/WebM frame read, seek, EOF, invalid input and cancellation: four checks normally and four with sanitizers. 24 fps normalized, not adaptive streaming. |
| 2026-12-14 10:10:26 | 2026-12-14 02:10:26 | 01:08:19 | ecca5936 | 14/100 | **Implied DOM and empty boxes**. Dynamic CSS 2 → 7 qualifying matches of 22, 12 → 2 script errors. Static WPT 42/42 and Blink 16/16. 34.657 s isolated smoke. [Report](../tools/dynamic/results/ce27c5e141.json). |
| 2026-12-14 10:13:02 | 2026-12-14 02:13:02 | 01:10:55 | 1bef94f3 | 15/100 | **Video inside an HTML page**. 18 GTK states; seven synthetic loopback requests, double-buffered playback, pause, seek, tab switch and detached player. 2.283 s build, 3.920 s control test, 40.798 s full smoke. Static 42/42 and 16/16; scripted 7/22. Not YouTube. |
| 2026-12-14 10:16:17 | 2026-12-14 02:16:17 | 01:14:10 | cf0ded42 | 16/100 | **Inline CSSOM and transformed containers**. 11/22 changed and matching scripted pairs; 42/42 static and 16/16 Blink. Isolated full smoke: 41.186 s. |
| 2026-12-14 10:17:56 | 2026-12-14 02:17:56 | 01:15:49 | d03fb85a | 16/100 | **Portable media descriptor fallback**. Linux fallback, 2.403 s regular and 2.667 s sanitizers. No macOS runtime test. |
| 2026-12-14 10:19:38 | 2026-12-14 02:19:38 | 01:17:31 | 0f0c4fa9 | 16/100 | **Broader CSS comparison**. Pinned, independently selected 129 additional WPT references. 63/129 nominal matches vs 123 for Chrome; at least six visually misleading matches. [Review](../tools/wpt-wide/README.md). |
| 2026-12-14 10:19:38 | 2026-12-14 02:19:38 | 01:17:31 | e9d9d6c9 | 17/100 | **Generated CSS boxes and initial DOM geometry**. Wider static CSS 68/129, dynamic 17 controlled matches with one script error. Isolated smoke: 37.504 s. |
| 2026-12-14 10:22:36 | 2026-12-14 02:22:36 | 01:20:29 | 686b2f09 | 18/100 | **Unicode punctuation, case transforms and indents**. First letter and line styling, text transform and indentation. Additional CSS 89/129 nominal vs Chrome 123. Dynamic 17 changed, 21 raw. 34.894 s isolated smoke. [Static](../tools/wpt-wide/results/f5e9504b13.json), [dynamic](../tools/dynamic/results/f5e9504b13.json). |
| 2026-12-14 10:26:54 | 2026-12-14 02:26:54 | 01:24:47 | 74d8a405 | 18/100 | **Cascade layers and media queries**. 19/22 controlled matches with 3 unchanged pairs. Both engines matched 22/22 raw. Zero script errors here. Wider CSS 89/129; 42/42 and 16/16 earlier static samples. Build 2.967 s, core 1.693 s, smoke 34.797 s, 214.7 MiB sampled harness peak PSS. [Dynamic report](../tools/dynamic/results/f3bacf5dc5.json). |
| 2026-12-14 10:32:37 | 2026-12-14 02:32:37 | 01:30:30 | ac3495a7 | 19/100 | **Color spaces and group opacity**. 2.392 s build, 35.187 s smoke. Additional CSS 101/129 vs Chrome 123; 100 shared raw matches but only 2 identical whole-page outputs against Chrome. [Audit](../tools/wpt-wide/results/4d1948a2f5-cross-engine.json). |
| 2026-12-14 10:36:00 | 2026-12-14 02:36:00 | 01:33:53 | 89aca640 | 20/100 | **Native Find and navigation**. Find in page, explicit search, scroll restoration and bounded Refresh. 3.287 s build, 6.247 s focused controls, 35.145 s smoke. Google search reached a JavaScript-required page, not results. |
| 2026-12-14 10:44:12 | 2026-12-14 02:44:12 | 01:42:05 | 77c8e486 | 21/100 | **Inline audio and DOM events**. Muted by default, SDL dummy output tested. 46.660 s smoke, 37 bridge checks and 19 GUI control states. Synchronous DOM 42/123 strict vs 120/123 Chrome on the adapter. [Method](../tools/wpt-dom/README.md). |
| 2026-12-14 10:49:21 | 2026-12-14 02:49:21 | 01:47:14 | ce2bf669 | 22/100 | **Scoped DOM matching and attributes**. 54 script bridge checks. Strict DOM 108/123 vs Chrome 120, including 61/61 selector and 8/8 attribute cases. 39.235 s smoke, 218.2 MiB harness peak PSS. [Detailed results](../tools/wpt-dom/results/6a3b039ec6.json). |
| 2026-12-14 10:53:53 | 2026-12-14 02:53:53 | 01:51:46 | 6a3f0177 | 23/100 | **Detached document trees, fragments and clones**. 63 bridge checks, 42.844 s smoke. Strict synchronous DOM 120/123, all of Chrome’s 120 passes; two inconclusive cases and one unsupported port. [Report](../tools/wpt-dom/results/d867d8deaf.json). |
| 2026-12-14 10:59:03 | 2026-12-14 02:59:03 | 01:56:56 | dd881652 | 25/100 | **Persistent local button interaction**. 11 real GTK states, including rapid clicks, keyboard, navigation and a timed-out handler. 1.440 s GUI check, 46.447 s smoke. Browser and worker hashes recorded in [DOM check](../tools/wpt-dom/results/e432b3f2ed.json). Safe local gallery below. |
| 2026-12-14 11:01:38 | 2026-12-14 03:01:38 | 01:59:31 | 10152d74 | 26/100 | **Bounded audio / camera file-source preview**. Settings-only input studio, not MediaDevices. Five GTK checks including synthetic MP4/WebM, audio meter and end-of-loop. Standalone alternate-codec and sanitizer checks. 2.860 s build, 59.019 s smoke, 215.7 MiB peak sampled harness PSS. |
| 2026-12-14 11:13:03 | 2026-12-14 03:13:03 | 02:10:56 | c120bbf7 | 27/100 | **Shared table columns, display contents and text shaping**. 19 C checks, 4.020 s build, 48.242 s smoke, 215.9 MiB peak sampled harness PSS. [129 WPT reftests](../tools/wpt-wide/results/4601ce0ff4.json): 124 raw matches, 119 of Chrome’s 123 passes, just 2 cross-engine pixel-identical pairs. Dynamic 19/22 controlled, static 42/42, Blink 16/16, synchronous DOM 120/123. |
| 2026-12-14 11:16:46 | 2026-12-14 03:16:46 | 02:14:39 | 8b4f2a60 | 28/100 | **Flexible rows and columns**. 20 C checks, 3.764 s build, 60.584 s isolated smoke, 220.3 MiB sampled harness PSS. [Separate 100-pair Flexbox sample](../tools/wpt-flex/README.md): 22→33 nonuniform matches, 11→8 visibly flagged after the revised glyph review. Three actual regressions under review. 124/129 wider CSS, 119 shared with Chrome. |
| 2026-12-14 11:19:35 | 2026-12-14 03:19:35 | 02:17:28 | 223350b5 | 29/100 | **Process-isolated HTML media in development build**. 9/9 [isolated decoder checks](../media/decoder/README.md), 9/9 pop-out and audio, 7/7 legacy. 3.880 s build, 58.669 s smoke (228.0 MiB sampled harness PSS). Synthetic local MP4/WebM decoder processes ~29 MiB RSS each. Linux x86-64 exact-version opt-in build only; remote media still disabled. |
| 2026-12-14 11:23:58 | 2026-12-14 03:23:58 | 02:21:51 | 6d9f9789 | 30/100 | **Structural pseudo-classes and safer flex sizing**. 21 C checks, 5.454 s build, 59.608 s smoke, 219.0 MiB sampled harness PSS. 51/100 nonuniform Flexbox matches vs Chrome 98 (automated pair check, not visual confirmation). Structural An+B, natural column minimums and safe overflow. |
| 2026-12-14 11:27:53 | 2026-12-14 03:27:53 | 02:25:46 | 645c376b | 31/100 | **Editable local page controls and classic scripts**. 20 interactive GTK states, 68 script checks, 3.193 s build, 64.070 s smoke, 221.0 MiB sampled harness PSS. 42/42 WPT and 16/16 Blink static, 19/22 dynamic with controls, 119/129 shared wide, 120/123 synchronous DOM. External classic .js files are opt-in, local and bounded. [Remote gates](../docs/REMOTE_JS_GATES.md) remain open. |
| 2026-12-14 11:32:49 | 2026-12-14 03:32:49 | 02:30:42 | c57ec007 | 32/100 | **Foreground timers and microtask delivery**. 23 GTK states, 73 script checks. Build 2.293 s, 51.456 s smoke, 221.2 MiB sampled PSS. Cancel and teardown tests; timers remain bounded. Flex visual review of 6d9f978: 51 nonuniform matches, 6 obvious false matches, 45 at most plausible. One regression isolated. |
| 2026-12-14 11:35:20 | 2026-12-14 03:35:20 | 02:33:13 | bede2b98 | 32/100 | **Resource monitoring expanded**. Linux GTK 2.858 s, mean 41.4% CPU (100% is one logical core), 77.68 MiB peak sampled PSS. +0.001 MiB artifacts, 0.012 MiB writes; no flags. Full baseline/exit memory and disk accounting applies to subsequent tests, not earlier milestones. |
| 2026-12-14 11:39:45 | 2026-12-14 03:39:45 | 02:37:38 | 7ffb2079 | 34/100 | **Input lab: page-specific synthetic media**. 39 GTK states, 78 script checks, 4 native permission tests. Verified typed-array samples and visible solid frames, denial, per-source consent, revocation and reload on synthetic data only. Build 5.050 s, smoke 53.343 s; mean CPU 50.1%, 221.8 MiB peak sampled tree PSS, 29.20 MiB block writes and +1.00 MiB artifacts; no alerts. Table flex sizing corrected: 52/100 nonuniform pairs, 45 failures, 3 uniform. |

## Original safe visuals

Approximate capture times for archived images are original file modification times. The named commit is the related feature checkpoint, not a claim that the exact committed binary made a pre-commit capture. Reproductions, if any, are identified separately.

- [First native window](visuals/first-window.png) · Isolated local home, before initial engine commit · 2026-12-14 09:14:11 UTC / 2026-12-14 01:14:11 PST · +00:12:04 · related f881bc6
- [Native form rendering](visuals/forms.png) · Synthetic local form fixture · 2026-12-14 09:41:52 UTC / 2026-12-14 01:41:52 PST · +00:39:45 · related 7ed8445
- [User-Agent settings](visuals/ua-controls.png) · Reproduced during later synthetic GTK smoke testing; actual capture time recorded below · 2026-12-14 09:57:39 UTC / 2026-12-14 01:57:39 PST · +00:55:32 · related accbf42
- [Playing inside the page](visuals/inline-video.png) · Original local GTK smoke using synthetic media. Captured page surface, not an online player. · 2026-12-14 10:12:27 UTC / 2026-12-14 02:12:27 PST · +01:10:20 · related 1bef94f
- [Field Atlas · Tidal pools](visuals/field-atlas-1.png) · Synthetic local GTK test on private Xvfb, pre-commit build. Initial local page with listener registration. · 2026-12-14 10:56:48 UTC / 2026-12-14 02:56:48 PST · +01:54:41 · related dd88165
- [Field Atlas · Redwood groves](visuals/field-atlas-2.png) · Synthetic local GTK test on private Xvfb, pre-commit build. After saving the first stop and clicking Next habitat. · 2026-12-14 10:56:49 UTC / 2026-12-14 02:56:49 PST · +01:54:42 · related dd88165
- [Field Atlas · High desert](visuals/field-atlas-3.png) · Synthetic local GTK test on private Xvfb, pre-commit build. Two saved stops after rapid sequential clicks. · 2026-12-14 10:56:49 UTC / 2026-12-14 02:56:49 PST · +01:54:42 · related dd88165
- [Reading room · All titles](visuals/reading-room-1.png) · Post-commit local GTK app on private Xvfb. Synthetic data, no remote scripting. · 2026-12-14 11:28:00 UTC / 2026-12-14 03:28:00 PST · +02:25:53 · related 645c376
- [Reading room · Starred essays](visuals/reading-room-2.png) · Post-commit local GTK app on private Xvfb. Synthetic data, no remote scripting. · 2026-12-14 11:28:00 UTC / 2026-12-14 03:28:00 PST · +02:25:53 · related 645c376
- [Reading room · A pinned note](visuals/reading-room-3.png) · Post-commit local GTK app on private Xvfb. Synthetic data, no remote scripting. · 2026-12-14 11:28:00 UTC / 2026-12-14 03:28:00 PST · +02:25:53 · related 645c376
- [Input lab · Blue and silence](visuals/input-lab-1.png) · Pre-commit 0519a17d / 06c8363f, local GTK page on private Xvfb; synthetic sources only. · 2026-12-14 11:37:33 UTC / 2026-12-14 03:37:33 PST · +02:35:26 · related 7ffb207
- [Input lab · Revoked](visuals/input-lab-2.png) · Pre-commit 0519a17d / 06c8363f, local GTK page on private Xvfb; synthetic sources only. · 2026-12-14 11:37:34 UTC / 2026-12-14 03:37:34 PST · +02:35:27 · related 7ffb207
- [Input lab · Black](visuals/input-lab-3.png) · Pre-commit 0519a17d / 06c8363f, local GTK page on private Xvfb; synthetic sources only. · 2026-12-14 11:37:34 UTC / 2026-12-14 03:37:34 PST · +02:35:27 · related 7ffb207

Full hashes, UTC timestamps and proofs: [timeline.json](timeline.json). Refresh after review with `/usr/bin/python3 tools/timeline.py`.
