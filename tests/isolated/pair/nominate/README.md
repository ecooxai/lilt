# Disconnected original-slot preflight

This is a build-only sizing and admission test. Its process includes the **wire
projection** from the private pair profile but **no interpreter**. The existing
signed lesson pair and its 32 KiB, seven-slot packet are unchanged. Neither
this test nor its hash allowlist can authorize, ingest or run site scripts.

## Sequence

1. `examples.py` constructs pages and independently records each parser slot:
   original 1-based ordinal, opening byte, raw-body range, direct parent
   opening offset (or head/body), ordinary phase and intended role. Fixtures
   include six ordinary external scripts plus one with no .js suffix, inline
   programs, inert JSON, nested structure, defer/async and an integrity check.
   The generator is the independent source of expected offsets and roles,
   **not** an independent standards-complete HTML parser.
2. `prepare.py` checks the hashes of the existing private policy and catalog
   code and extracts their unchanged predicates. It also hashes the finite
   inputs and authoring maps. These are deterministic test pins, not signatures,
   TLS, proof of acquisition, or integrity protection against a build change.
3. After namespace, filter, image, descriptor and resource checks, the parent
   sends **only** a case number, deadline and pinned document. Lilt reconstructs
   all original spans, validates supported attributes against the DOM, rejects
   ambiguous raw fields, intersects two CSP fields and the earlier meta, and
   runs both the unchanged suffix-sensitive predicate and the independent
   stricter context/path checks. The sole omission must be due to suffix;
   a name that ends differently is not by itself permission.
4. The real C projection runs with every external script withheld. Header,
   map, policy, nomination or projection failure here means the supervisor
   sends no response packet. The compiled example also provides synthetic
   declared response lengths; both packed sizes must fit before intake. Only a checked full summary from the same
   confined process opens a second write on that private pipe. This does
   not model socket access. No observer acquires a network capability.
5. The guest requires the predeclared synthetic response sequence by ordinal,
   phase, exact URL, status, single raw MIME and length, text bytes, UTF-8 and
   strongest available SRI. It constructs A with zero code bytes for the
   candidate, then B with the checked candidate. A and B here are size
   measurements in **one process**, not independent dispatched realms.
   The exact declared length of every slot is checked again at intake.
   Projection checks retain the original source attribute and DOM parent,
   validate each program geometry and compare normalized commitments
   internally. No code in either plan dispatches.
6. The parent requires exact stage and counts, no output beyond the fixed
   schema, clean exit and disappearance of the nested process chain. The
   preflight never emits source, names or values.

## Hard limits and exclusions

The 2 MiB document, 8 MiB per asset and 12 MiB combined upper bounds are
outer ceilings. The actual projection is stricter: 256 runtime nodes, 96
script slots, 256 KiB per state record, 512 KiB total state and **4 MiB
including terminators** per planned role. Exceeding a smaller cap wins.
The candidate adds no program bytes in A; it costs its UTF-8 size **plus
one** in B. No assembly may infer these sizes from HTML or aggregate transfer
size alone. There is no 12 MiB bundle flag in this build.

All examples are invented. Only canonical tags and a subset of directives,
fields and origins are modeled. The post-input commitments describe this
limited projection, not complete desktop state. Peer/chain authentication,
general HTML/CSP compatibility, acquisition grants and time accounting across
a full transaction, separation of two real arms, and mapping into an
independently supervised decision remain **out of scope**. Test success gives
no evidence that a real document fits this profile or a video can play.

## Reproduce from the project root

```sh
/usr/bin/python3 tests/monitor.py nomination-build make -s -j2 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/pair/nominate/build.mk offline-nomination
/usr/bin/python3 tests/monitor.py nomination-run /usr/bin/python3 -B -O tests/isolated/pair/nominate/probe.py
```

Use unique monitor labels. Check both exit codes and resource flags. Compact
results are in `build/isolated/pair/nominate/report.json`. No URLs, files or
application switches can be supplied to the probe.

## One ordered-field integration check

`offline-ordered` reuses **one** existing long, invented document and its
unchanged authored byte map, applying two source-bearing HTTP fields, one
dedicated Trusted Types field, and an earlier meta policy. The guest's
private pipes accept only the single pinned envelope and the matching
resource sequence. This is not a real site transcript or a remote input
option.

The response collector from `src/net.c` processes the ordered in-memory
header values. The guest compares them to the originals, validates each
source-bearing field and meta restriction, and calls the same pure C
policy compiler with **all four** layers and each executable slot's actual
nonce. The only recognized third field has the fixed required-markup and
name restrictions, never additional source rules. Nothing falls back to
a joined-only policy. The first stage reports numeric original ordinals,
role and loading phase, total inert text, declared packed extents, and the
number of compiled profiles. The supervising test requires exact agreement
with the authored map before sending any of the seven synthetic resource
records. The same two projection and normalized-byte checks then run.

```sh
/usr/bin/python3 tests/monitor.py ordered-build make -s -j5 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/pair/nominate/build.mk offline-ordered offline-nomination
/usr/bin/python3 tests/monitor.py ordered-test /usr/bin/python3 -B -O tests/isolated/pair/nominate/probe.py --ordered
/usr/bin/python3 tests/monitor.py prior-gate /usr/bin/python3 -B -O tests/isolated/pair/nominate/probe.py
```

The ordered result is separate: `build/isolated/pair/nominate/ordered.json`.
The binary retains the libsoup header primitives only, not an HTTP session.
No socket, signing service, script VM, display, dynamic request or media
device is made available. The fixture's declared lengths and its authored
slot map are testing oracles, **not** facts one can assume about a real
network response. A real document-only check must stop before resources
and explicitly mark their sizes unknown.
