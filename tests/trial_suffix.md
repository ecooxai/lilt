## Same-origin extensionless classic script check

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
CARGO_NET_OFFLINE=true /usr/bin/python3 tests/monitor.py suffix \
  make -s -j1 -f Makefile -f tests/trial_suffix.mk extensionless-fixture
```

Run from a prepared Linux dual-engine checkout. The independent test-only C
loader accepts only a numeric loopback port, a bounded fixture count and a
temporary CA file. It first checks that normal trust rejects the temporary
server. No CA is installed. The fixture runner uses the existing per-session
HTTPS and `acquire_for` path, two private TLS ports and a fresh directory
containing the two same-inode engine packages in sequence.

The intended result is the actual document title after running the script,
not a filename match or successful GET. Both JavaScript MIME types,
relative URLs, query, fragment, normalized paths, a classic script served
as `.mjs`, integrity, a same-origin redirect, and a script with exactly
4095 usable bytes plus one terminator are exercised. A later or deferred
provider legitimately comes too late for a synchronous consumer. A
deferred pair in document order can consume the provider.

The test also counts requests and verifies no second-origin access,
no credentials, and no script execution after CSP, integrity, MIME, status,
redirect, or byte-budget failures. Some refused responses contain the very
same valid script bytes as the positive control so a parser exception cannot
masquerade as MIME enforcement. Every resource carries `nosniff`.

### Three deliberately different scopes

- The local-file reader restricts filenames to a sibling `.js` or `.mjs`
  beneath the document directory. An extensionless file has no trusted HTTP
  Content-Type, so this test does not relax local file handling.
- The ordinary private HTTPS fixture path requires a script context,
  private origin, policy, bounds, valid JavaScript MIME and any declared
  integrity. Its loading decision does not depend on a filename suffix.
- The disconnected site diagnostic has a separate, more conservative
  URL grammar. A `not .js` reason there describes a test-profile exclusion,
  not the contents of that resource or a causal explanation for any
  particular script error. No public acquisition settings were changed.

These are project-authored controls, not WPT or a real-site milestone.
See `tests/isolated/screen/offline/README.md` for the separate pin-only
order comparison.
