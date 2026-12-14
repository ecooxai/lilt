# Lilt · isolated Vulkan + WebGPU C bridge

This Linux x86-64 experiment exercises wgpu-native's C ABI, Vulkan adapter
selection, command encoding, WGSL vertex and fragment shaders, a vertex buffer,
rasterization, asynchronous buffer mapping and RGBA readback. **It does not
implement general browser WebGPU or WebGL.** It uses no window system and does
not install a browser capability. Cairo / OpenGL browsing remains independent.

## Reproduce

Run from the project root, selecting unique report names and reviewing each
resource report before the next command. No root privileges or system installs.
The only downloads are explicit pinned fetches. The private broker requires
Linux x86-64, Ubuntu Jammy-style library layout, bwrap, a C11 compiler, a Vulkan
loader, unzip and sha256sum. Driver selection is local to each child process.

```sh
/usr/bin/python3 tests/monitor.py gpu-fetch taskset -c 0-3 sh gpu/fetch.sh
/usr/bin/python3 tests/monitor.py gpu-build taskset -c 0-3 sh gpu/build.sh
# Optional dedicated CPU adapter for compatible Ubuntu 22.04 hosts:
/usr/bin/python3 tests/monitor.py gpu-lvp taskset -c 0-3 sh gpu/lavapipe.sh
/usr/bin/python3 tests/monitor.py gpu-check taskset -c 0-3 sh gpu/check.sh --series
/usr/bin/python3 tests/monitor.py gpu-host taskset -c 0-3 sh gpu/host-test.sh --require-both
```

Omit `--require-both` when both modes are not installed. The ordinary native
CLI is `build/gpu/lilt-gpu (--hardware|--software) [--self-test|--series]`,
emits a JSON object and exits 0 for success, 77 for no matching adapter, 1 for
failure or 2 for usage. Only direct diagnostics include driver labels, which
must not be relayed to pages. `gpu/check.sh` tests default driver selection
and missing drivers in fresh processes; with the optional local fixture it
also tests CPU-only selection. A GPU-unavailable result never implies a
hardware WebGPU implementation, nor does it prevent ordinary CPU browsing.

## Provenance

* [wgpu-native v29.0.1.1](https://github.com/gfx-rs/wgpu-native/releases/tag/v29.0.1.1)
  by gfx-rs, licensed [MIT](https://github.com/gfx-rs/wgpu-native/blob/v29.0.1.1/LICENSE.MIT)
  or Apache-2.0. Upstream's precompiled shared library is implemented in Rust;
  no Rust or C++ project source or browser engine is used. We compile against
  the matching archive's C headers. The official release archive
  `wgpu-linux-x86_64-release.zip` SHA-256 is
  `95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a`
  per [GitHub release assets](https://github.com/gfx-rs/wgpu-native/releases/expanded_assets/v29.0.1.1).
  Both fetch and offline build verify the pinned digest before extraction.
* [Mesa Vulkan drivers for Ubuntu 22.04](https://archive.ubuntu.com/ubuntu/pool/main/m/mesa/mesa-vulkan-drivers_23.2.1-1ubuntu3.1~22.04.4_amd64.deb)
  amd64, version `23.2.1-1ubuntu3.1~22.04.4`, SHA-256
  `f863c419ffafef9a83bfb8c67363f0798ea39e11da7c12766613e493dd643ca8`
  pinned from the host's Ubuntu jammy-updates main APT package index. Extract
  only the LVP driver, its ICD manifest and the distro copyright/license inventory
  (`build/gpu/lavapipe/usr/share/doc/mesa-vulkan-drivers/copyright`); Mesa
  contains multiple licenses. Requires libLLVM-15 and the other package runtime
  libraries already installed. The private manifest references the adjacent
  library tree; no global ICDs or search paths are changed.

These scripts are for developer verification, not binary redistribution.
Review all dependency licenses before shipping. No downloaded archive,
shared library, object, probe, runtime cache or device metadata belongs in git.

## Interface and scope

* Native-only `gpu.h`: `lg_open`, `lg_render`, `lg_mesh`, `lg_close`.
  One owner thread, cached device, pipeline, same-size texture/view/map buffer
  and vertex capacity. Never call directly from a script, UI event or renderer.
  Direct probes use the local driver, not the host broker.
* Broker `gpu/host.h`: include this header and link **only** `build/gpu/host.o`
  in a trusted Linux process. No external WGPU headers, GTK, browser engine or
  Rust link required there. Supply the absolute, trusted build/gpu directory
  and the separately selected LG_HARDWARE or LG_SOFTWARE. Never accept either
  value from a page, and do not allow web content to modify tools or libraries.
  Both calls block up to a 2 s transaction deadline plus process cleanup;
  use an independent host task with sole ownership of its child's wait status.
  On errors discard the frame and expose a real rejection. Never retry a
  failed hardware request as CPU without an explicit change of mode.
* `lg_host_query` returns only mode and three native device limits, not web
  device capabilities. `lg_host_submit` accepts one color-only, single-sample
  render pass, one clear, and zero or one non-indexed triangle-list draw of
  3–4095 vertices, a multiple of three. Vertices are 24 bytes, clip-space
  Float32x2 XY with +Y up and premultiplied Float32x4 RGBA; finite XY ∈ [-1,1],
  finite 0 ≤ R,G,B ≤ A ≤ 1. Clear uses the same RGBA rules, rounded to 8-bit.
  There is no depth, blending, multisampling, indexing, or texture sampling.
  Dimensions 1–1024 on each axis. Output is top-down tightly packed RGBA8Unorm,
  up to 4 MiB, never a pointer into mapped driver memory. Alpha is already
  premultiplied; a little-endian Cairo ARGB32 consumer needs R/B exchange.
* Internal `wire.h`: a new process for every query and submit. Fixed 64-byte
  little-endian header each way, magic, version, operation, nonzero document
  generation, frame (0 for query; nonzero for submit), body byte count, shape
  and profile. The request carries only 0–98,280 bytes of numeric input; the
  response is capabilities or exactly the requested frame. Require exact EOF
  and child success before releasing a private result to the caller. The
  parent must reject stale, reordered or detached results for the current
  document. No paths, mode, WGSL text, driver handles or extra file descriptors
  cross from the script to the driver.
* Linux isolation: empty inherited environment, private bwrap namespaces,
  read-only system libraries and driver manifests, no home/profile or
  display sockets, isolated proc, synthetic /dev, tmpfs, no added capabilities.
  NVIDIA-only hardware profile mounts **only** /dev/nvidiactl and /dev/nvidia0
  from host devices. No modeset, UVM, shared display or generic /dev bind.
  The CPU profile sees neither node, only the private Lavapipe library and
  manifest. Seccomp after process startup disallows new sockets, connections,
  exec and selected privileged operations. A bounded request and CPU/elapsed
  limits reduce risk but are **not** a production driver sandbox: a GPU device
  still accesses driver ioctls; native virtual address space and per-driver
  internal allocations are not browser heap limits. Only trusted synthetic
  local tests are authorized. Absent prerequisites are not silently bypassed.

## Review gate for a future script-facing test profile

This is an integration contract, **not** a claim that JS WebGPU or a
conformance suite passes. Do not install the API in ordinary internet
documents based on this probe alone.

1. A trusted harness opts an isolated, secure, local synthetic document into
   one explicit mode. Query the native worker before resolving
   `navigator.gpu.requestAdapter()`; resolve null if unavailable. A successful
   adapter applies only to this document. Use async promises for requestDevice,
   no fake successful feature or limit negotiation. Return `rgba8unorm` as
   the preferred format in this profile. Native limits are not the subset's
   safe limits. Never expose adapter names, PCI IDs or file paths.
2. `canvas.getContext('webgpu')` owns a per-document, per-canvas handle.
   `configure` validates device, rgba8unorm, premultiplied mode, dimensions,
   and supported usage. Invalidate current textures and unfinished command
   lists on reconfigure, device destroy, document replacement or resize.
   A stale callback cannot paint into a later document or different canvas.
3. For `createShaderModule`, compare exact UTF-8 byte length and bytes against
   `LG_VERTEX_WGSL` in `gpu/profile.h`. Reject any other source, including
   extra data after a NUL. Never send source to the child; use the immutable
   built-in profile. No general parser, no partial regex matcher. The
   `LG_TRIANGLE_WGSL` constant is for the standalone native CLI only.
4. For the sole supported `createRenderPipeline`, require the approved
   module, entries `vs` and `fs`, no constants, auto layout with no resource
   bindings, triangle-list, one 24-byte vertex layout (XY float32x2 at
   offset 0/location 0; RGBA float32x4 at offset 8/location 1), no cull,
   depth, blend or multisampling. The decoded, copied vertex data sent to the
   broker must be separately bounds-checked; do not authorize native pointers
   from a script. Restrict bytes per document, draws and total outstanding
   work. The format and dimensions here are test policy, not W3C minima.
5. Enforce encoder/pass states, owned texture/view, one color attachment,
   clear/store only. Require exactly zero or one draw, no indexing,
   instanceCount=1, firstVertex=firstInstance=0. Require end before finish and
   a single submit; detach or expire prior objects as appropriate. Reject
   unsupported signatures and invalid states conspicuously (exception,
   captured validation error, or rejected promise as appropriate), never a
   silent no-op. On worker timeout or protocol failure discard the entire
   result and signal device loss. A visible frame is required in addition
   to method return values.
6. The next genuine WebGPU milestone would be GPU-process lifetime, resource
   IDs, memory and overdraw accounting, a reviewed shader compiler boundary,
   command validation, loss semantics and CTS/WPT tests. WebGL2 needs a
   separate ES 3 context and validation path; it is not implied by Vulkan,
   WebGPU or the existing GL compositor.

## Synthetic Linux acceptance · 2026-12-14 UTC

WTDLA, no X11/Wayland access, four CPUs allowed via taskset. The separate
native driver probe identified NVIDIA Tesla T4 (580.196.07, Vulkan 1.4.312)
and the explicit CPU-only profile identified Mesa 23.2.1 llvmpipe LLVM 15.0.7.
The active default device limits in both modes were 8192 for 2D textures,
4 bind groups and 268435456 bytes for buffers; the wire protocol is smaller.

* Six native adapter selections: hardware-only default accepted, CPU on
  driver-only host unavailable; no-ICD mode unavailable for both; CPU-only
  mode hardware unavailable and CPU accepted. Each successful adapter checked
  55,407 pixels including 12,987 inside the built-in triangle, 180 changing
  640×360 meshes (41,472,000 additional pixels), and rejected 9 invalid frame
  requests and 4 invalid meshes. No GUI or real page execution.
* Each broker mode opened an actual isolated device, cleared 127×73 and
  submitted a maximum-size vertex buffer (4,095 vertices, three form a green
  triangle and the rest are degenerate) into a 1024² target. Exactly 1,057,847
  checked pixels per adapter; 294,912 green. The broker rejected 16 invalid
  or unavailable calls, 7 invalid worker envelopes and 4 stale/malformed
  replies. Cancelled and reaped an incomplete request after 120 ms.
* Query / clear / maximum submit in one monitored run including worker startup:
  T4 322 / 337 / 327 ms; CPU 46 / 53 / 107 ms. Not browser frame-rate
  measurements. This design trades throughput for one-shot isolation.
  First hardware initialization needed NVIDIA's small EGL vendor manifest;
  a zero-file-size limit caused SIGXFSZ during NVIDIA startup, resolved with
  a 16 MiB per-file scratch cap and disabled shader caches.
* Combined native series + broker run `gpu-final1813`: 3.030 s elapsed,
  1.467 s reported child CPU, 65.0 MiB sampled peak process-tree PSS,
  180908 KiB max individual RSS, +0.03 MiB project artifacts, 0.219 MiB
  reported writes, no monitor flags. Four process-tree samples; host available
  memory 118628.8→118503.3 MiB, disk free 1000969.64→1000969.64 MiB.
  Short-lived namespace processes can evade one-second PSS and CPU sampling;
  do not interpret these values as a total driver memory or GPU power budget.
