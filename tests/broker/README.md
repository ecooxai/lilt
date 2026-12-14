# Private HTTPS acquisition test

Separate Linux-only, **not a browser flag or network service**. The C broker
requests a fixed two-response synthetic catalog from a generated TLS fixture
bound to 127.0.0.1. Nothing in this test enables public JavaScript, media
playback, a user profile, real capture or website-specific handling.

From the repository root, with the normal project toolchain plus OpenSSL:

```sh
/usr/bin/python3 tests/monitor.py obs-build make -s -j30 -f Makefile -f tests/observer/build.mk observer
/usr/bin/python3 tests/monitor.py broker-build make -s -j30 -f Makefile -f tests/broker/build.mk test-broker
/usr/bin/python3 tests/monitor.py broker-test /usr/bin/python3 tests/broker/probe.py
/usr/bin/python3 tests/monitor.py broker-optimized /usr/bin/python3 -O tests/broker/probe.py
```

## Deliberate limits

* No URL input. The harness supplies only the ephemeral loopback port; the
  TLS identity, HTTP authority, document and script paths, content types,
  policy, exact sizes and SHA-256 pins are fixed. The loopback connection
  and TLS identity are deliberately separate: a GIO TLS stream validates
  the chain and name `lilt.invalid` with the temporary CA, not the host's
  default trust store. No trust, hosts, DNS or browser settings are changed.
* No credentials, cookies, proxying or redirect following. Read framing is
  limited to a 4 KiB response header per resource and fixed manifest lengths.
  Reject non-200, unexpected representation or policy, cookie/refresh
  headers, changed or incomplete payload, and oversize data. The aggregate
  1.5-second cooperative cancellation deadline includes both exchanges.
* No observer input until both approved responses form the complete,
  hash-pinned transcript. The external test harness also validates the exact
  bytes, starts a fresh confined observer, and requires a clean exit after
  the exact result: two accepted scripts, no misses/denials/errors, marker
  mask 31 (the four edits plus the untouched control). Every rejected
  transfer must return zero transcript bytes. No observer has a socket.
* Two success paths surround 15 independent refusals, including endpoint
  identity checks, cancellation partway through the second body and a
  delayed response. Normal and optimized Python both enforce the mandatory
  checks; the Python code is fixture orchestration only.

The acquisition process, private fixture harness and observer are separate.
This is not a general HTTPS client, an external trust policy, an HTML
renderer, or a proof that third-party code or real sites are ready.
