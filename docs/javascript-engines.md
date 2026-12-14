# JavaScript workers

## Use

On Linux, build the complete package with `make -j5 browser`. Start
`./build/lilt`, open **Settings → JavaScript engine**, select **V8** or
**Lilt · QuickJS**, save, and reload. V8 is the default in a complete
installation. The second entry is Lilt’s original QuickJS-based backend, not
a new from-scratch ECMAScript interpreter. This switch does not grant any
permissions. The normal browser still enables local scripts only when
requested; remote JavaScript remains a separate, disconnected experiment.

For a one-off local comparison, from this checkout:

    mkdir -p tmp
    printf '%s\n' '<!doctype html><title>waiting</title><script>document.title=typeof Intl</script>' >tmp/vm.html
    ./build/lilt --js-worker
    ./build/lilt --dump --enable-local-scripts --js-engine v8 tmp/vm.html
    ./build/lilt --dump --enable-local-scripts --js-engine quickjs tmp/vm.html

In these two specific pinned builds, the example title is `object` on V8 and
`undefined` on QuickJS. The CLI flag overrides the saved preference for one
launch. `--js-worker` resolves the configured sibling name without executing a
page. A load captures the choice once; changing Settings does not migrate an
active realm. Preferences are atomic per-user strings in
`$XDG_CONFIG_HOME/lilt/js-engine` (or `~/.config/lilt/js-engine`). No page,
configuration file or environment variable may supply a path to a worker.

Install both workers, `lilt-js`, `lilt-js-v8`, and the
`lilt-js-v8.required` marker with the browser and its other helpers. A
selected worker that is absent, invalid, or fails is an error; the same
script is **not** rerun on another VM. The marker distinguishes an incomplete
full installation from a deliberate minimal package. `make all scripts` on
a clean checkout still builds the original small QuickJS-only variant,
without downloading V8. A profile explicitly selecting V8 requires the full
package.

## Source and runtime boundary

Lilt's application and both adapters are C11. They share the DOM, Web APIs,
module resolution policy, event loop, browser IPC and display primitives.
`src/v8/abi.h` declares the subset of the pinned C ABI that is used;
`core.h`, `object.h`, `call.h`, `modules.h` and `runtime.h` implement the
adapter. This is neither Chromium nor a Node/Deno host. V8 is a third-party
C++ language runtime, **not** the web platform. The host does not gain
Chromium's rendering engine, APIs, media stack, or webpage compatibility.

V8 runs without JIT, WebAssembly, atomics waits, or platform worker threads.
During bootstrap, the child initializes the static ICU data, allocator and
single realm. Before the ready marker or any page bytes, Linux applies the
worker’s syscall filter, data and CPU limits. No new executable mappings,
permission upgrades, file opening or network operations are available to
page code. The child exits after one document. This is a bounded prototype,
not a security audit.

* V8 requests a 14 MiB old generation, 1 MiB semi-spaces and 384 KiB JS stack.
  Hard limits include 96 MiB data and 1 CPU second per process. Oilpan reserves
  a large inaccessible address range: reserved address space is not RSS.
  Startup temporarily allows up to 64 GiB **virtual** address space, lowered
  to the observed footprint plus 96 MiB before input in the regular worker.
* The additional disconnected observer cannot read procfs from inside its
  private filesystem. It instead uses a fixed 17,240 MiB virtual limit.
  Before delivering input, the independent outer observer confirms an actual
  anonymous, inaccessible reservation leaving at most 256 MiB of usable
  address space, ≤96 MiB RSS/data, executable identity, limits, no privileges,
  a single thread and exactly the two expected pipes. Other observers retain
  their pre-existing bounds. No normal browser or network switch starts this
  observer.

## Build inputs

In addition to the normal dependencies, use GNU binutils, libstdc++, curl,
gzip, unzip, sha256sum and a compatible Cargo toolchain. Do not substitute an
unreviewed binary or change the C ABI version. The V8 **archives are
downloaded**, not built from source. Google’s [embedding
guide](https://v8.dev/docs/embed) describes a source build. This package
instead uses [Deno’s browserless V8 distribution](https://github.com/denoland/rusty_v8/releases/tag/v158.1.0),
not an official Google standalone binary.

* `make v8-archives` checks the direct x86-64 and ARM64 archive downloads for
  Linux GNU and macOS against [release SHA-256
  digests](https://github.com/denoland/rusty_v8/releases/expanded_assets/v158.1.0)
  embedded in `tools/v8.sh`. Runtime version check: `15.8.62.23-rusty`.
  Linux x86-64 is the **only executed** target here. Archive verification
  and inspecting an object’s CPU type are not runtime tests. The Linux
  filters, GNU object linkage, and ABI must be ported and tested before
  claiming macOS or Android support.
* The upstream archive imports Temporal symbols from a separate library.
  [Deno’s Cargo.lock](https://github.com/denoland/rusty_v8/blob/v158.1.0/Cargo.lock)
  pins [temporal_capi 0.2.3](https://crates.io/crates/temporal_capi/0.2.3).
  No compatible pinned binary was found in the [upstream release](https://github.com/boa-dev/temporal/releases/tag/v0.2.3).
  `tools/v8_temporal.sh` verifies the source crate and builds **only this
  third-party dependency** and its locked dependencies with Cargo. Lilt
  itself contains no Rust or C++ source. Cargo/rustc 1.100.0 were used on
  WTDLA. Use `CARGO_NET_OFFLINE=true` with a populated Cargo cache.
* `tools/v8_icu.sh` verifies [Unicode ICU 78.3](https://github.com/unicode-org/icu/releases/expanded_assets/release-78.3)
  little-endian common data and embeds it in a read-only section. The
  runtime requires no filesystem-based ICU or snapshot fetch.
* The ignored dependency cache is under `build/deps/v8`. Pinned checksums
  verify content, not code signing. See [the pin manifest](v8-pins.txt)
  for this specific machine’s reproducibility record. No release binaries
  are checked in. Before redistributing compiled artifacts, audit the full
  bundled dependency tree and include all required notices. The [top-level
  third-party licenses](licenses/v8/) are starting points, not a claim of
  exhaustive transitive review.

## Rechecking

From the repository root, use a private Xvfb environment, not the shared
preview or a personal profile. Use a unique monitor name per run, inspect
`tmp/NAME.json` and `tmp/NAME.out`, and check every warning. For example:

    /usr/bin/python3 tests/monitor.py vm-controls make -s -j5 engine-check
    /usr/bin/python3 tests/monitor.py vm-network make -s -j5 engine-fixture-check
    /usr/bin/python3 tests/monitor.py vm-cpu sh tests/cpu_only.sh --dual-vm
    /usr/bin/python3 tests/monitor.py vm-compare /usr/bin/python3 tools/engine_compare.py --jobs 5
    /usr/bin/python3 tests/monitor.py vm-observer make -s -j5 -f Makefile -f tests/observer/build.mk -f tests/isolated/build.mk -f tests/isolated/build-v8.mk isolated-v8-controls

The paired comparison needs the same pinned inputs and Chrome/Node tools as
the individual cohorts. It preserves each original case identity and checks
the actual worker digest. Its job is to detect **differences**, not to turn
shared failures into passes. Reftests that do not demonstrably depend on
scripts remain inconclusive. The module vectors are project-authored.
The disconnected observer command is synthetic only; no public URL is an
input.

On a host prepared for the existing WebGPU fixture, use the same monitor
around `make -s -j4 -f Makefile -f tests/webgpu/build.mk webgpu-fixture-dual`,
then run `/usr/bin/python3 tests/webgpu/verify.py` once normally and once with
`--v8`. This is an isolated local test of the broker's fixed operations, not
arbitrary page shaders or hardware access in the script process.

[Machine-readable results](../evidence/standards/v8-cae5d22.json) include
worker SHA-256 values, startup RSS observations, per-cohort outcomes,
sampled resource usage, and isolated synthetic checks. These results do not
establish full-site operation or Chromium performance.
