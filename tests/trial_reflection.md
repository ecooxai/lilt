# Blocked parser slots: private integration contract

This is **test-only**. It is a web compatibility check, not an execution
permission, a live origin integration, or a WPT pass rate. The descriptor
wire exists only in `LILT_TEST_NETWORK` and the separately signed
[offline fixture pair](isolated/pair/README.md) under `LILT_OFFLINE_PAIR`.
Do not enable either define in a browser release or the disconnected
real-origin observer.

## Reproduce on Linux

From a complete, verified dual-runtime checkout with media support, in a
private workspace without a display:

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
export CARGO_NET_OFFLINE=true
/usr/bin/python3 tests/monitor.py verify-slots make -s -j1 -f Makefile -f tests/trial_reflection.mk reflection-fixture
/usr/bin/python3 tests/monitor.py verify-slots-q /usr/bin/python3 -B tests/trial_network.py
/usr/bin/python3 tests/monitor.py verify-slots-v /usr/bin/python3 -B tests/v8_fixture.py network
```

Use unique run names and check each monitor report before the next
command. Chrome is used only for the independent comparison via an
ephemeral profile. For changes to shared code, also run the normal GTK
and script regression groups on isolated test displays.

## What is compared

The numeric loopback loader first refuses the temporary server certificate.
It then trusts the fixture root on that session alone, with no proxy or
persistent profile. Every case uses one private HTTPS document, one
ordinary acquisition of eligible same-origin resources, and two fresh
document identities parsed from the same immutable response. The
restricted document copies only common authorized programs; its chosen
node has neither a code buffer nor an executable URL. The ordinary
document receives exactly what the existing policy, integrity, MIME and
resource gates accepted for it. No failed check is made executable.

The two script workers run **sequentially** with no permission to fetch.
They have no follow-up resource grants. The driver checks the exact GET
inventory, test audience, absence of credentials, zero secondary-origin
requests and zero follow-up broker calls, including on mutation and
reinsertion. It records identities of the two workers, driver and parser
helpers and rejects a changed executable. See `tmp/reflection-report.json`.

- The wire treats each inert descriptor as one of at most 96 ordered
  records. Only a matching descriptor may have a zero-length interval.
  It carries no source byte, not even an empty program terminator. A
  separate role bit is checked before reading any variable-length payload
  and checked against each program kind. The host checks the returned
  catalog shape. Denied-only or canceled batches need no interpreter.
- Visibility is tested before the parser reaches the candidate and from a
  later script. The latter compares the original parent, preceding and
  following sibling, current script, live collection, indexed and named
  lookup, and supported fields against an independent parse of the authored
  tag. A deferred provider is still unrun at that point in both arms.
- The provider in the deliberate error check sets a Window marker,
  declares a classic top-level var, function and let, then throws. The
  next program must run, see the marker/var/function on Window and the
  let only by identifier. In the restricted run the consumer requires
  all to be absent. A separate native Chrome file check uses the same
  producer and state reader, plus omitted and nonce-withheld cases.
  Chrome file policy is not the private HTTPS loader's policy.

The old private protocol omitted the entire denied node. The new
restricted DOM is therefore not an exact replay of older observer DOMs.
This projection deliberately withholds nonces, raw denied inline bodies
and event-handler code. It does not model normal network failure event
timing, all HTML attributes, a streaming parser, or arbitrary async order.
Inert nodes themselves schedule no artificial load/error or execution.
Only the common reader observes the effects of ordinary successful
programs. This is not the separately proposed two-phase public-origin
comparison: there is no public URL argument, shared live response, pair
identity attestation, aggregate field diagnostic or authority increase.
