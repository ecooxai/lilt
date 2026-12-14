# Lilt / paired standards evidence

Generate the report immediately after a complete monitored candidate run,
before rebuilding either executable. For example, the prefix `perm44`
corresponds to `tmp/perm44-smoke.json` and the other reports from that gate.

```sh
/usr/bin/python3 tests/monitor.py perm44-report /usr/bin/python3 tools/paired.py perm44 evidence/standards/perm44.json
```

- Each selected cohort stands alone. Read **both**, **Chrome only**,
  **Lilt only**, **neither**, and the two timeout counts together with
  `ids`. The four outcomes partition every case; timeouts are a subset of
  the non-passing side, not another denominator. Incomplete or failed
  runners must be reported separately; this tool does not count a missing
  report as a successful or a timed-out case.
- Static, Blink, dynamic, wide and flex use a pinned **same-engine**
  test/reference rendering check. They do not require pixel equality
  across browsers. The Chrome 156 render baselines are reused, not newly
  timed. Dynamic requires a detectable change versus scripts disabled.
  Uniform cases are excluded from matches. Both sides can be wrong in
  exactly the same way: inspect the separate visual reviews.
- Script cohorts compare raw Lilt adapter returns with the original Chrome
  harness outcome and check Chrome's adapter agrees. A P0 is a return
  without an explicit assertion. T0 is a thrown exception before any
  assertion, **not** a timeout. The separate `strict_shared` field keeps
  the underlying harness's positive-evidence checks. A Lilt-only raw
  result is not verified superiority; inspect the assertion traces first.
- URL href and origin reuse the same 70 vectors through the C probe; do
  not sum them. Blink cases are Chromium regressions, not WPT. The module
  and empty time-range project checks are not included.
- Only the selected inputs, harnesses and builds are compared. These are
  neither full WPT totals nor measures of site compatibility or speed.
  The monitor records (including resource flags) stay in the private
  working directory; only digests are included here.
