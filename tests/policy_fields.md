# Ordered response policies on the ordinary C HTTPS path

The final response parser preserves each enforced Content-Security-Policy
value in the order provided by libsoup. It records bounded end offsets in
the existing joined string instead of permanently doubling the text.
`response_policy_fields` copies those slices only for callers requesting
their own NULL-terminated vector (release with `g_strfreev`). A field can
contain comma-separated policy layers. Do not split at commas to infer
the number of original fields. This is fidelity to parsed values, not wire
header spelling, surrounding whitespace, folding, or names normalized by
the HTTP library. Report-Only values are not enforced and are not returned.

- **No enforced fields:** NULL vector, no joined response policy, no drop.
- **Present empty value:** one empty string. This is not authority.
- **Lost boundaries or over budget:** no vector. Crossing the 16-field
  or 16,384-byte joined bound discards the entire set, marks it dropped,
  and supplies only the restrictive denial to the ordinary source-list
  evaluator. No prefix or replacement is returned as a genuine field.
- **Copied or manufactured joined-only response:** no field map. A caller
  requiring exact fields must decline rather than guess.

## Isolated verification

Use fresh monitoring labels. These targets are separate from the running
preview and contain no call to a public origin:

```sh
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY
/usr/bin/python3 tests/monitor.py field-build make -s -j30 -f Makefile -f tests/policy_fields.mk policy-fields
/usr/bin/python3 tests/monitor.py field-check build/policy-fields/check
/usr/bin/python3 tests/monitor.py field-https /usr/bin/python3 -B -O tests/policy_fields.py
```

The test runs a temporary IP-only TLS service using a private test CA.
The system trust path must first reject the certificate. A per-session
database then accepts the synthetic leaf. Only generated page paths and
a fixed same-origin redirect are used. Anonymous requests, the final URL
sequence, header values and individual field checksums, joined policy,
and the ordinary image and inline source decisions are verified. The
test never starts a JavaScript interpreter or loads a subresource.
The report goes to `build/policy-fields/report.json`.

On thirty authored cases the production collector is exercised before
a separate **test-only** policy compiler checks the returned fields against
the actual nonce on the parsed script element. This is a direct call to
the pure C policy parser, not a script turn. Its fifteen recognized cases
check layer count, enforcement, name intersection and duplicates. The
remaining fifteen must not produce a usable profile. A single comma-joined
field, two fields and three fields contain the same joined bytes but must
have **different** ordered field checksums. Five cases use precisely the
same policy values as the [signed, disconnected test](isolated/typed/README.md).
Those processes remain separate: no network response bytes are supplied to
the script runner. This fixture checks response fields, not meta policies,
response-to-observer signing or completeness of real-world CSP support.

The browser still uses its original source-list evaluator. Retaining a
Trusted Types directive does not enforce it. The private typed conversion
control, public observer and ordinary browser remain distinct. The suite
does not establish live site eligibility, permission to execute code,
or video playback.
