# Disconnected response-bundle presenter

This **test-only Linux/x86-64** target connects the existing v5 document
and script consumer to two disposable processes. It does not change the
desktop browser, obtain a page, sign in, or enable an online site. There
is no URL, display, file or site selector in the command-line interface.

* The C supervisor reads one bounded pipe, ending at EOF. It verifies the
  numeric v5 lengths, status, zero hops, reserved origin, MIME and exact
  length, then binds the immutable bytes with SHA-256. This verifies
  transport continuity, **not authenticity or approval of a website**.
* Only the disconnected renderer receives the bytes. Before transfer, the
  parent separately checks identity and confinement, including both pipes,
  an empty environment, the private namespace set, no device mounts, zero
  effective capabilities, seccomp and process limits. It runs behind the
  same clean launcher as the existing isolated trials. The renderer has
  no X socket and no network or file authority. It recomputes the digest.
* The document, CSS engine, script-policy logic, QuickJS interpreter, DOM
  result checks, geometry and Cairo surface construction all run there.
  No test selects an allowed shape, color, result hash, script digest or
  position in this code. V5 still limits documents to 2 MiB, the combined
  transcript to 12 MiB and separately supplied classic scripts to seven
  (8 MiB each). The page URL must be `https://lilt.invalid/manual`.
  Only the existing strict nonce-based script subset and same-origin
  classic paths are supported. Missing, extra or refused scripts block
  before presentation. The existing CLI refuses a single
  unhandled script exception. With multiple scripts, a subsequent successful
  source still gets its turn and the numeric error count accompanies the
  commit. Neither case counts as a script pass.
* A successful guest produces one static surface, or one pre-dispatch and
  one post-commit surface. Exactly 800 × 600 RGB24, 1,440,000 bytes each.
  Record kinds, dimensions, counters, sequence, generation and document
  binding are checked. The supervisor needs EOF **and a clean guest exit**
  before opening a separate GTK viewer with fresh identifiers.
  Both namespace-init exit orders are legal. An init or inner process
  reparented to the supervisor must be waited and return the expected
  status. Otherwise the exact PID must be gone. The original single
  shutdown deadline applies. The harness rechecks all recorded PIDs
  independently, including before presentation. The viewer
  rereads the native pixels before acknowledging the frame. It has no
  script or document parser and no user profile. A private Xvfb with its
  own authority, no TCP or MIT-SHM and no normal desktop is mandatory.
* This is a finite first-paint gate, not an interactive player. The deliberate
  per-frame dwell is for observing the actual window; these timings are not
  browsing-speed results. No media loading, external stylesheet or image
  loader, user input, arbitrary network request, local file or credentials.
  The small grid text path supports short ASCII lines only. Unsupported
  scripts, overflow, unhandled rendering and abnormal exits are not passes.
  The two-frame path is intentionally separate from the small, manifest-
  pinned interactive C lab.

### Reproduce with generated, local-only inputs

From the project root, after the normal QuickJS build dependencies:

```sh
/usr/bin/python3 tests/monitor.py present-build make -s -j1 \
  -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk \
  -f tests/isolated/paint.mk -f tests/isolated/screen/screen.mk \
  -f tests/isolated/screen/lab/lab.mk \
  -f tests/isolated/screen/offline/offline.mk lilt-present
env -u DISPLAY -u XAUTHORITY -u WAYLAND_DISPLAY \
  /usr/bin/python3 tests/monitor.py present-check \
  /usr/bin/python3 -B -O tests/isolated/screen/offline/verify.py
```

The test harness alone generates controlled local inputs, launches the
private Xvfb, and inspects the actual window PNGs and metadata. The staged
C executable and its three peers are in `build/isolated/presenter`. The
journal case takes the existing no-JS scanner through two approved tag
offsets and uses the ordinary v5 bundle formatter. Asset bytes come from
an in-memory map, not a network or any new loader authority. The matched
copy is presented only after its bytes equal the independent encoder.
Other cases vary color, width, height and vertical reflow. Output:
`tmp/present90/report.json`. No real website or desktop is involved.
