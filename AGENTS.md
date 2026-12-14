# Lilt maintenance

- Build the app in C11 only. No WebKit, Chromium/Blink, Firefox/Gecko, or embedded browser widgets. Third-party C libraries handle network, fonts, graphics, codecs and the isolated optional ECMAScript interpreter; Lilt owns DOM, style, layout, paint and navigation.
- Start in this repository's primary checkout. Inspect `git status -sb`, `git worktree list` and `agent/continue.md`; archive a replaced handoff under `agent/archive/`. Preserve local edits; no automatic public push.
- Use `make -j30` at most on a 32-CPU machine, respecting cgroup limits, available RAM and shared load. Run CPU/RSS samples at one-second intervals for significant tests. Do not compare warm UI loads to cold screenshots or run performance measurements against a saturated system.
- Gate changes on `make check`, `make gui-check` on a private display, local media tests and WPT subset comparisons. Keep browser code and fixture automation separate. Unmatched, blank and featureless comparisons are not proof of standards conformance.
- Treat every page as untrusted. No input-device activation without explicit user action. No TLS bypass, codec network protocol shortcuts, automatic file navigation from remote pages, unrestricted JS or permission shortcuts. Keep tests synthetic and unauthenticated.
- The project is a prototype, not a secure daily browser. Report pass counts with denominators, score each iteration against 100 = Chromium daily readiness, and do not describe a score below 99 as completion.

