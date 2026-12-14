# Content Security Policy: style and image markers

These are **project diagnostics**, not official WPT results, CSP certification
or a remote script test. No script runs in these pages.

From the repository root, with Python 3, Pillow and Google Chrome available:

    env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tools/wpt-policy/run.py --binary build/lilt

The runner uses tests/monitor.py on each browser batch. Use --smoke for
the unrestricted and restricted pages only. A separate --chrome-http
option is provided for environments with working top-level loopback in
Chrome. Profiles are temporary. No certificate or browser security
settings are changed. The HTML fixtures use a fixed demonstration nonce,
not a value suitable for real deployment.

## Checks

* **Lilt HTTP loopback:** 20 synthetic pages at a fresh 127.0.0.1 port.
  Each document has a visible text witness. Four 72 by 40 pixel markers
  report external CSS (#184cce), an embedded stylesheet (#16a44a), a
  style attribute (#ac39bf) and a PNG (#df7526), in that order. A pass
  requires the correct HTTP status, title, zero scripts, visible text,
  exactly 2880 or zero pixels of each color, and exact document, CSS
  and PNG request counts. Denied resources must not be requested.
  Headers cover default fallback, element vs attribute rules, nonce,
  SHA-256/384/512, unsafe-hashes, combined and repeated policies, and
  additional meta restrictions. This does not test other CSP directives.
* **Lilt and Chrome file comparison:** same 20 inline-style expectations
  with each policy moved into a meta element. External CSS and PNG tags
  are omitted, so these checks say nothing about HTTP loading. Four
  additional cases use the original policy and style markup from
  [pinned WPT style-src sources](https://github.com/web-platform-tests/wpt/tree/9c8fd7bacaf0f7f00945ca2907a271370c275eb8/content-security-policy/style-src),
  recorded in pinned.json with source hashes. The surrounding HTML, text
  witness and color check are local. We do not execute testharness.js
  or check violation events. Blue must cover over 1000 pixels when
  allowed or exactly zero when blocked.
* A headless Chrome loopback smoke trial timed out at 12 s before a valid
  result. There is **no Chrome HTTP result** in this snapshot. The
  file comparison is a separate, narrower run.

## Frozen d7b63d71

* Lilt HTTP: 20/20; 20 documents, 7 CSS GETs and 7 PNG GETs. The other
  13 CSS and 13 image decisions had no matching request and no marker.
* Lilt and Chrome for Testing 156.0.8078.47: both 24/24 local file cases,
  including all four adapted source checks. Allowed blue backgrounds
  covered 479397 and 479392 pixels respectively; blocked ones covered 0.
* See results/d7b63d71.json for the exact binary hash, per-page observations
  and monitored resources. Batch durations include screenshot processing
  and disposable profiles and must not be used as a speed comparison.
