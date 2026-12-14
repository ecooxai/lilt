# Autonomous custom elements · pinned offline WPT excerpt

This is a compatibility sample, **not** wptrunner or a full WPT score. From
the repository root, keep the CLI and lilt-js together and run:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-custom/run.py --jobs 4 --binary build/lilt
```

The script uses the existing local wpt-dom driver and wpt-stream reporting
adapter. It verifies both executable hashes before and after, prints a private
scratch directory and writes report.json there. Separate tests/monitor.py
sessions for Chrome and Lilt track elapsed time, CPU, memory and disk; a
flag stops comparison. Short-lived tasks can fall between memory samples.
Durations include harness work and do not measure general browser performance.

### What is covered

- 45 selected Window cases across eight files, pinned to
  [WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/custom-elements).
  The manifest lists SHA-256 and inclusive 1-based line ranges; empty ranges
  mean a complete file. First use fetches missing files from the official
  repository into ignored .work; subsequent runs are offline. Neither
  browser opens any remote page. No third-party custom element polyfills.
- Registry (17): interface, nonconstructors, registering HTMLElement, new
  instances, all get and whenDefined cases. Reverse lookup (3): all getName
  cases except customized built-ins. Constructors (5) cover two direct
  negative controls and three positive subclassing cases. createElement (2)
  covers ordinary and undefined options, omitting exception reporting cases
  and their setup. Reference test names, bodies and assertions are unchanged.
- Attribute callbacks (13) split into two independent pages retaining each
  fixture's setup: ten ordinary, reflected, style, parser and clone cases;
  three namespace and Attr-node cases. Connection/disconnection (4) checks
  both an element and its ancestor in the current document. The inlined
  upstream helper contains only attribute logging, the original definition
  factory, and the current-document entry of document_types. One full
  nested-reaction ordering test checks an existing connected tree.
- **Not measured:** shadow trees, customized built-ins, document import,
  separate documents or realms, template contents, resource loading,
  iframe/parser interleaving, scoped registries, and form association.
  No support for these features should be inferred from this sample.

### How the comparison is scored

Chrome runs the selected fixture bytes first with the original pinned
testharness.js plus a result collector, then through the same minimal adapter
as the Lilt file-only --enable-local-scripts --dump path. The adapter runs
synchronous tests and serial promise_test bodies, with predicates copied
verbatim from testharness.js. A Chrome result, registration name hash, or
count mismatch invalidates the comparison. Missing/incomplete Lilt output
or mismatched registration leaves that entire page unsupported.

P = normal return, F = assertion failure, T/R/E = type/reference/other
error, U = unsupported output. Digits give explicit assertion counts.
Strict matches require Chrome and Lilt to pass with the same positive count.
P0 is reported separately as inconclusive. Five out-of-band positive guards
check lookup, reverse lookup, direct construction, existing-element upgrade
and a pending promise resolved upon definition. Selected negative, identity
and empty-registry cases also require the relevant positive guard. Separate
adapter controls cover signed zero, array mismatch, missing API, no checks,
and successful and failed Promise assertions. Controls never enter the 45.

### Recorded snapshots

- Baseline CLI a8a8b274 + worker 960d5ee0: 0/45 raw and strict;
  43 unsupported and two failed assertions. Chrome 156.0.8078.47:
  45/45 raw; 44 directly asserted and one no-throw.
- Candidate CLI 58632a8e + worker 0576cb17: 41/45 raw; 40/44 directly asserted
  matched Chrome; one P0. All five auxiliary guards passed. Two assertion failures
  (direct HTMLElement construction and nested reaction order), two unsupported
  (HTML and SVG Attr-node operations). Chrome 45/45 raw, 44 directly asserted.
- Candidate CLI 58632a8e + worker f75f00c1: 45/45 raw, 44 positive assertion
  matches and one no-throw in both. Native Attr handles, constructor identity
  and an element-local reaction queue closed the remaining gaps in this
  sample. This does not establish broader components or site support.
