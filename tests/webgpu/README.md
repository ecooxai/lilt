# Scripted WebGPU to Lilt canvas · offline hardware and software probe

This is a deliberately bounded feature build **not** exposed to ordinary pages.
An embedded local HTML page uses navigator.gpu, adapter and device promises,
a WebGPU canvas context, and a vertex buffer and command encoder to draw a
colored triangle. The C browser parser, isolated QuickJS worker, DOM reply
validation, style, layout, and Cairo screenshot path are the ones used by
Lilt. The test runner is not a GPU simulator: a separate wgpu-native helper
encodes and reads back the commands on a Vulkan device.

## Scope

* Fixed RGBA8 premultiplied output. One authorized canvas with its initial
  dimensions, one generation, and one submission per local document. No
  arbitrary HTML or scripts are accepted by this executable.
* One exact WGSL source and pipeline profile, 24-byte XY/RGBA vertices,
  triangle lists of up to 4095 vertices, or an attachment clear. No arbitrary
  shaders cross the process boundary. No compute, mapping from script,
  texture uploads, loss recovery, continuous presentation or WebGL.
* Interpreter never loads or touches a GPU driver. The host owns the adapter,
  document/lease generation, validates the entire returned DOM and frame,
  rejects stale, malformed, non-finite, detached or reused records and sends
  the fixed command to a fresh restricted process. The host uses premultiplied
  readback pixels for the canvas image in the normal Lilt renderer.
* A successful JS queue.submit is not counted as rendered output; verify.py
  inspects the resulting PNGs. The missing-adapter case must leave the canvas
  matte untouched and return a null adapter. Normal CPU page fallback without
  GPU support is a separate GTK test, not a software WebGPU claim.

Follow [the broker prerequisites](../../gpu/README.md), including the optional
local Mesa driver for the dual-adapter test. From the repository root:

~~~sh
/usr/bin/python3 tests/monitor.py webgpu-build make -s -j6 -f Makefile -f tests/webgpu/build.mk webgpu-fixture
env -u DISPLAY -u WAYLAND_DISPLAY /usr/bin/python3 tests/monitor.py webgpu-check /usr/bin/python3 tests/webgpu/verify.py
~~~

On the dedicated Linux test host with both adapters, all nine 320×180 panel
checks passed, including a full attachment clear, a 16,080-pixel interpolated
triangle, and another triangle after 38 negative validation checks. This is a
local project test, not WPT, a frame-rate benchmark or complete WebGPU. See
[case data, timestamps, resource measurements and binary hashes](../../evidence/standards/webgpu66.json).
The one-second monitor may miss short-lived driver helpers.
