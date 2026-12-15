# Private HTTPS, one disconnected startup

Acceptance test, **not a live site or playback test**. No URL option.
Production binaries do not depend on this profile. The C11 targets use
Lilt’s libsoup transport, parser, DOM, CSS, QuickJS and offscreen Cairo.
Python generates independent lab content, supervises finite grants and
checks fixed-size results. No page source, URL, key, stack, pixel or media
data leaves the isolated renderer.

Run from the checkout with the verified development dependencies, using
fresh monitor labels for each run:

```sh
unset DISPLAY XAUTHORITY WAYLAND_DISPLAY
/usr/bin/python3 tests/monitor.py tx-build make -s -j5 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/fields/build.mk -f tests/isolated/typed/build.mk \
  -f tests/isolated/bootstrap/build.mk -f tests/isolated/provenance/build.mk private-provenance
/usr/bin/python3 tests/monitor.py tx-check /usr/bin/python3 -B -O tests/isolated/provenance/check_tx.py
```

Check `tmp/tx-{build,check}.{out,json}` and
`build/isolated/provenance/report.json`. Treat monitor flags, partial
output, a process that has not cleanly exited, or assertion mismatch as a
failed run. Hashes identify executables, not the origin of network data.

## One authority and one lease

1. A private loopback CA and port are limited to this test. The server
   independently generates route names, document nonce, script values
   and integrity metadata for each transaction. Only its finite route
   manifest is passed to the owner. Expected bodies and script bytes are
   not precompiled into either recipient.
2. Only the document and per-asset collectors have HTTPS access. Both
   verify the loopback peer, private TLS, exact final address, one GET,
   numeric status, parsed MIME/charset, framing, UTF-8 and byte limits.
   No redirect, cookie jar, login, proxy or decoder. Enforced policy fields
   stay separate; report-only is not enforced. This is parsed libsoup
   evidence, **not** raw HTTP octets. The server is HTTP/1.1, including a
   chunked case.
3. Two disconnected no-VM processes independently walk the same receipt:
   a strict lexical recognizer and the Lilt DOM projection. They must agree
   on the whole ordered catalog of parser slots, spans, parents, roles,
   policy counts and known sizes. They consult the same policy compiler;
   these are not two independent CSP implementations. The parent checks
   byte ranges, ordering and the exact finite grant set. A syntactically
   valid path alone grants nothing. Any missing grant rejects the entire
   transaction before an asset is collected.
4. Each receipt is tied to its original slot, route, transaction and
   document. The owner signs an Ed25519 assignment covering the active
   challenge, map commitment, indexed response lengths and digests and
   allowed action mode. A verified pipe conveys the verifier key before
   content, never a page or receipt. The owner’s ephemeral secret stays
   out of the guest. The owner’s real transport, process and pipe checks
   establish trust, not a digest on its own.
5. Only the last image links an interpreter. It verifies the assignment,
   response commitments, fields and original map; rechecks URL, integrity
   and aggregate size; and constructs the native script descriptors
   **before** evaluation. Parser-owned external script attributes never
   go through page setters. Async uses the already-available queue, not
   real network scheduling. The first synchronous classic exception is
   attributed to its original slot and dispatch number without exporting
   source, stack or the exception.
6. Isolated children have no sockets, user files, desktop or devices.
   A single 12 s lease covers acquisition, decision and teardown; each
   disconnected guest has ≤2.4 s. Native bounds: 2 MiB per receipt, 12
   MiB collectively, seven assets, 96 original slots, 256 initial runtime
   rows and 4 MiB packed code including terminators. External sizes are
   unknown until received.

## Result semantics

The positive fixtures use inert JSON, ordered and deferred classics,
layered CSP with mandatory nonces, Trusted Types, script-created nodes
and a real Lilt input action. They check an attached, newly painted empty
video surface and a hit-tested Play button. A response requires a changed
label on the same control and altered RGB pixels. A silent handler, a
disabled test action, a deliberate deferred exception and refused or
cancelled transactions cannot count as successful clicks.

No page-originated requests, decoder, audio, devices, viewer or site
access. Excludes HTML correction, ambiguous attributes, unrecognized CSP,
modules, external scripts without required integrity metadata, dynamic
resources, arbitrary URLs and live navigation. This profile cannot be
reused as a public issuer. Any such work requires separate authorization
and review; never give real content to this private key path.
