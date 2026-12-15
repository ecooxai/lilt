# Ordinary HTTPS → confined startup, with a real control event

This is a private regression test. It has no live-site option, user profile,
media source, player decoder, visible window, GPU or direct desktop access.
It verifies a **request to start**, not playback.

## Run on Linux

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
/usr/bin/python3 tests/monitor.py private-build make -s -j4 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/fields/build.mk -f tests/isolated/typed/build.mk -f tests/isolated/bootstrap/build.mk bootstrap-private
/usr/bin/python3 tests/monitor.py private-check /usr/bin/python3 -B -O tests/isolated/bootstrap/run.py
```

Report: `build/isolated/bootstrap/report.json`. The counts and executable hashes
are safe to retain. The fixture signer and public diagnostic are not used.

## What is checked

1. A fresh, test-scoped IPv4 loopback HTTPS server serves an invented page and
   script. The normal libsoup transport uses a numeric status, verifies the
   temporary certificate and peer, and retains distinct **parsed** enforced
   policy values. No raw-wire, trailer or HTTP/2 coverage claim. The private
   server uses HTTP/1.1. Neither redirects nor credential-bearing requests
   are allowed. The document collector and no-VM inventory are unchanged
   profiles. A different, separately built collector can only get the
   controller from the same loopback port.
2. A single 12-second parent lease covers both requests and all child
   processes. The disconnected no-VM check runs first. The parent requires
   the exact original approved fixture document and fields, plus a complete
   slot plan, before independently authorizing the one fixed controller
   request. No path or request comes from the renderer. Each nested
   receiver has at most 2.4 seconds. The parent checks executable identity,
   containment, pipe ownership, byte counts, EOF and process-chain teardown.
3. Both receipts enter a separate sandboxed QuickJS process. This process
   rechecks the lease, one port, fixed URLs, envelope lengths, integrity,
   MIME, source order, each effective policy, SRI and embedded fixture pins.
   The checksum protects consistency; the trusted ordinary transport and
   parent establish provenance. The normal 4 MiB program ceiling applies;
   each input envelope is limited to 2 MiB. No active load, device grant
   or dynamic script capability is exposed. Trusted Types here covers
   the inert markup subset only.
4. The external controller reads the earlier JSON and derives its UI
   through ordinary DOM methods. It must reject a plain markup string,
   then accept the policy-produced inert span. Neither media nor button
   is present in the original HTML. A native Cairo CPU layout and raster
   check verifies the connected 384×216 empty video surface and the
   128×48 control. Lilt hit-tests the button and sends one normal
   SCRIPT_CLICK action. The second committed frame must change the title,
   button label, class and the same 3,136 indicator pixels. The text renderer
   uses a private grid; there is no font-fidelity or visible-site claim.
5. Split vs comma-grouped policy values must yield identical 3-layer
   decisions, including denial before the resource. A conflicting
   report-only field is not enforced and cannot replace an enforced field.
   A missing listener, hidden button or unattached video cannot count as
   success. Additional cases cover a mismatched resource nonce, HTML MIME,
   redirect, SRI mismatch, stale lease and closed input before execution.

## Not a public runner

There is no generic grant, arbitrary URL, public DNS, normal user interaction
or script-triggered request on this path. Do not substitute another document
or reuse the fixture pins as origin authorization. A real startup diagnostic
requires an independent, reviewed broker for **one new response set**:
ordinary anonymous TLS and verified peers, separate enforced fields and
original parser ordinals, independent eligible URLs, actual lengths, exact
content and policy binding, complete cleanup and relative stage evidence.
Any unresolved policy, identity, budget, unsupported script kind or transport
error must stop that test. Dynamic requests, playable media and visible
presentation remain separate steps.
