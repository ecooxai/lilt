# Lilt handoff · 2026-12-14 UTC

Primary checkout ~/project/lilt (symlink under ~/repos), branch
gpt-6.3-astra/lilt. C11 only, no embedded web engine. No remote push.
Read AGENTS.md, inspect git status and worktrees first; preserve other work.
The user's daily browser target is at least 99/100 relative to Chromium at
100. This record is a development checkpoint, **not completion**.

## Verified

- 20:35 UTC · Linux desktop 3ecd5c4 **68/100**. Computed style
  from the renderer plus immediate declaration and attribute changes.
  61/62 shared, Chrome 62/62 on a selected CSSOM corpus. Both workers
  passed 15 extra controls and 21 CSSOM/paint tests. No support for live
  sheet.cssRules mutation; no synchronous geometry update. The earlier
  parallel compile ramped memory rapidly and was stopped. The observed
  serial build and complete 52-stage gate took 422s; no flags.
  Actual public search and playback pending.
  [Paired gate and resources](../evidence/standards/style75r.json).
  [Previous handoff](archive/continue-20261214-2035-style.md).

- 20:09 UTC · Linux desktop 92e31c1 **68/100**. Geometry and observer
  snapshots from the last GTK layout in both engines. Real private
  HTTPS players stayed unloaded at 0% and 25%, loaded at full visibility;
  five rendered frames per engine and no early requests. No public
  playback. Both returned all 79 selected cases, 78 asserted.
  49 monitored stages in 273s; no flags. No synchronous layout
  on same-turn edits, inline text fragments or visibility occlusion yet.
  [Paired gate and resources](../evidence/standards/lens74r.json).
  [Previous handoff](archive/continue-20261214-2009-geometry.md).

- 19:53 UTC · Linux desktop 4a94603 **68/100**, viewport and media queries
  in both isolated JavaScript workers and the native GTK renderer. New
  selected CSSOM subset: 50/50 normal returns in both VMs and Chrome,
  49 positive assertions, not full WPT. Private GTK zoom, resize, repaint
  and navigation exercised. 42 stages in 232 s, no resource flags.
  [Paired gate and resources](../evidence/standards/view73r.json).
  [Previous full technical log](archive/continue-20261214-1953-viewport.md).
  [Condensed milestones](../evidence/index.md).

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

- 211b1dd 68/100: Expose typed layout snapshots to getComputedStyle.
- 092f46c 68/100: Share declarations and normalize CSS property access.
- b9c121f 68/100: Apply same-turn style edits and named-attribute mutations.
- 3ecd5c4 68/100: Refresh the desktop after the 52-stage style gate.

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
