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

## Original safe visuals

Approximate capture times for archived images are original file modification times. The named commit is the related feature checkpoint, not a claim that the exact committed binary made a pre-commit capture. Reproductions, if any, are identified separately.

- [First native window](visuals/first-window.png) · Isolated local home, before initial engine commit · 2026-12-14 09:14:11 UTC / 2026-12-14 01:14:11 PST · +00:12:04 · related f881bc6
- [Native form rendering](visuals/forms.png) · Synthetic local form fixture · 2026-12-14 09:41:52 UTC / 2026-12-14 01:41:52 PST · +00:39:45 · related 7ed8445
- [User-Agent settings](visuals/ua-controls.png) · Reproduced during later synthetic GTK smoke testing; actual capture time recorded below · 2026-12-14 09:57:39 UTC / 2026-12-14 01:57:39 PST · +00:55:32 · related accbf42
- [Playing inside the page](visuals/inline-video.png) · Original local GTK smoke using synthetic media. Captured page surface, not an online player. · 2026-12-14 10:12:27 UTC / 2026-12-14 02:12:27 PST · +01:10:20 · related 1bef94f

Full hashes, UTC timestamps and proofs: [timeline.json](timeline.json). Refresh after review with `/usr/bin/python3 tools/timeline.py`.
