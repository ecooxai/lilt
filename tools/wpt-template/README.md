# Templates and importNode · selective Window WPT comparison

From the project root, with the normal Linux test dependencies:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-template/run.py --jobs 4 --binary build/lilt
```

Keep the matching lilt-js adjacent to lilt. Both executable identities are
verified before and after each run. Monitor logs are required for each
browser batch (tests/monitor.py, separate CPU/RAM/disk records). Samples
can miss short-lived work. Timings include harness overhead and are not
a browser speed comparison.

This is a **selected offline compatibility diagnostic**, not wptrunner.
It has three distinct denominators:

1. **Core, 14 upstream cases without innerHTML:** all seven cases of
   dom/nodes/Document-importNode.html and seven standalone createElement
   template cases across six files (type, inert contents owner, fragment,
   read-only attribute, changed owner, nested templates). The original
   upstream tests require document.implementation.createHTMLDocument.
2. **Additional upstream, seven cases requiring innerHTML:** all three
   template-clone-children tests and the four non-iframe clone owner tests.
   Report overall includes the above two cohorts only (21 total).
3. **Project only, 16 checks:** local.html checks a real HTML-parsed nested
   template, fragment ownership, connection, lookup, cloning and import
   without relying on innerHTML or another browsing context. Never added
   to the WPT totals. No remote content, iframe, event attributes, inline
   script inside template contents, or execution of template content.

Manifest line ranges are 1-based inclusive; [] means entire file. All
upstream input bytes are SHA-256 pinned to [WPT 9c8fd7ba](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8).
On first use, missing sources are downloaded to ignored .work. Browser
runs are file-only. The upstream common.js dependency is reduced to its
actual newHTMLDocument function, verbatim; no engine polyfills. Avoided
iframe, navigation, HTML parser timing, cycle and adversarial tests.

Chrome runs selected cases with original testharness.js and a collector,
then both engines use the wpt-stream minimal adapter with original WPT
assertions (including readonly and class string predicates). Lilt uses
--enable-local-scripts --dump. Chrome name/count/outcome disagreement
invalidates a run. Missing or differently registered cases in Lilt leave
their page unsupported. P/F = return/assertion failure; R/T/E = reference,
type or other error; U = missing output. Digits count explicit assertions.
Direct matches need matching positive assertion counts and Chrome passes.
Additional checks guard against hollow matches: require a genuinely
distinct document, real fragment/owner, parsed content before accepting
clone results, an actual prefix/namespace for imported Attr, and a positive
fragment append check for selected local tests. Missing guards withhold
credit rather than counting a false pass. Controls are not WPT cases.

## Results

- Baseline CLI 58632a8e + worker f75f00c1: 0/14 core and 0/7 secondary
  WPT (one failed assertion and 20 unsupported); 0/16 project checks.
  Chrome 156.0.8078.47 passed 13/14 core, 7/7 secondary and 16/16 project.
  Both Chrome runs failed the owner document class assertion in
  template-contents-owner-document-type.html:59. This test is retained;
  it cannot earn strict cross-browser credit against a failing reference.
- Chrome class diagnostic (separate, not another test): repeat up-1.html
  with the native completion collector returning [t.name,t.status,t.message]
  instead of [t.name,t.status]. Chrome 156 reported [object HTMLDocument]
  rather than [object Document]. See results/chrome156-class-string.json.
- Candidate CLI cd54f203 + worker 39c95567: 14/14 core and 7/7 secondary
  normal returns; 20 directly asserted matches and one Chrome-inconclusive
  (the owner-document class). Both passed 16/16 local controls separately.
  The bounded HTML fragment grammar is partial and has no script activation.
