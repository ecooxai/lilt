# A document-only policy inventory

`private-fields` accepts a temporary localhost TLS issuer and a numeric
loopback port. It cannot select a host, path or query. Run from the checkout:

```sh
/usr/bin/python3 tests/monitor.py fields-build make -s -j5 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/fields/build.mk private-fields
/usr/bin/python3 tests/monitor.py fields-test /usr/bin/python3 -B -O tests/isolated/fields/verify.py
```

Each case sends one GET to its own assigned document on the ephemeral TLS
server, with identity encoding and no credentials, proxy, cache, cookie jar,
redirects or content decoders. It requires exact server identity at connection,
completed connection and final peer, normal certificate checks, status 200,
one explicit text/html UTF-8 type and unambiguous framing. Only HTTP-parser
values are available to the app, not raw wire whitespace. Individual enforced
CSP field values retain order, case, length and boundaries. An empty field,
any overflow, incomplete document or ambiguous type is a refusal.

A fresh lease and two private pipes bind the current response to a supervisor
that verifies the exact executable. The SHA-256 trailer checks consistency;
it is neither authentication nor authority. The collector must exit before
the receiver gets any bytes. The second process is a disconnected seccomp
and namespace guest with no interpreter or rendering, file or network access.
The parent checks process, pipe, namespace and memory/CPU limits before input
and requires a complete, fixed 104-byte numeric response, EOF and reaping.
The coordinator allows 12 seconds for the transaction, reserving the last
2.4 seconds for the isolated stage. The complete envelope is at most 2 MiB,
the enforced list at most 16 values/layers and 16 KiB. These
constants are test budgets, not properties of the site.

The guest has no authored span map or expected script count. It uses Lilt's
normal markup parser, cross-checks offsets and ancestry, counts at most 96
non-template script slots including JSON, processes preceding meta policies,
and submits each nonce-bearing classic slot to the same strict C profile
compiler. Every protected slot sees all applicable fields. Late meta and
ambiguous script attributes are rejected rather than approximated. Known
wire bytes count inline code and JSON with a terminator each. JSON is
limited to 256 KiB each and 512 KiB total. Only these known contributions
are measured against 4 MiB; this is **not** a runtime projection or node
capacity check. No external length, MIME, integrity, packed total or
execution eligibility can be inferred. There are no external requests.
A non-.js source count is just a path shape, not an authorization.

Counts for unsupported directives use a bit mask: reporting 1, ancestors/
sandbox/forms 2, extra script constraints 4, styles 8, other resource classes
16, upgrade/mixed-content 32, other 64. Script/default source vocabulary:
inline 1, eval 2, report-sample 4, hash-like 8, scheme/host/wildcard-like
16, other 32. These are sightings, **not proof of the first failing token**.
The reported first issue comes from actual ordered validation, and 1/2/3
in first_kind mean inline/external/other. No names, policy values, source
strings, console text or page-provided addresses are exported.

These localhost tests use post-libsoup HTTP/1.1 fields. No raw-wire or
unannounced-trailer coverage is claimed. The private tests exercise two unrelated lengths/slot counts, separately
encoded and comma-combined CSP values, Content-Length and chunked framing,
policy denial and unsupported vocabulary, structural and transport refusals,
and altered receipt checks. They do not measure a public page or WPT.

## Strict, separate framing profile

No build or test here sends a website request. These checks use only a
fresh, controlled loopback TLS service or invented bytes with no network:

```sh
/usr/bin/python3 tests/monitor.py inventory-build make -s -j5 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/fields/build.mk watch-fields-build
/usr/bin/python3 tests/monitor.py inventory-peers build/isolated/fields/peer-check
/usr/bin/python3 tests/monitor.py inventory-private /usr/bin/python3 -B -O tests/isolated/fields/verify.py
/usr/bin/python3 tests/monitor.py inventory-framing /usr/bin/python3 -B -O tests/isolated/fields/verify.py --framed
/usr/bin/python3 tests/monitor.py inventory-observe /usr/bin/python3 -B -O tests/isolated/fields/controls.py
```

`strict.c` builds in two mutually exclusive profiles. The private image
uses only 127.0.0.1 with a temporary trust database. The separate fixed watch
image accepts no arguments, URL, certificate, selector or action. Its sole
target is the public Big Buck Bunny watch document on www.youtube.com:443.
Only the first IPv4 DNS answer may be used, checked for a permitted public
range before one direct connection. The connected address must match it
before and after TLS and at body completion. Normal system trust and TLS
hostname verification are required. HTTP/1.1 identity encoding only; one
fixed GET with no proxy, auth, cookies, cache or retries. No follow-up calls.

The strict collector rejects status changes, extra or ambiguous length and
media fields, folded lines, unsupported coding, chunk extensions, declared
or unannounced trailers and incomplete framing. Content-Length or a completed
bare chunk sequence is required, never a body delimited only by connection
close. This verifies framing, not a TLS close notification after the framed
message: the session is discarded immediately, never reused. It independently compares selected field values to the browser's
header map after HTTP whitespace removal. The decoded HTTP stream budget
(including headers and framing) and the final envelope are each ≤2 MiB.
The guest receives no network rights, VM, signed resource capability, input
events, credential store or visible output path. Early failures may have no
slot result. An accepted profile is still a **parse-only** result: external
policy authorization, source provenance, SRI, MIME, sizes, projection onto
runtime nodes, timing and executable safety are not established.

The manual one-shot requires prior independent review of the exact changes
and authorized scope, an unchanged control receipt, executable identity and
an exclusive attempt claim. Do not run it automatically, remove the claim,
or retry an ambiguous attempt. The supervisor creates and fsyncs an exclusive owner-only claim inside
its own local .git/lilt-document-claims directory. It contains only a UTC
timestamp, is separate from Git-managed files and survives build cleanup.
This applies to the supervisor, not a general filesystem hardening boundary. The local comparison leaves no
execution or network permissions in the shipping application.
