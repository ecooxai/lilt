#ifndef LILT_GPU_PROFILE_H
#define LILT_GPU_PROFILE_H

/* This is an exact byte contract for two trusted, immutable pipelines. A
 * matching string does not grant general shader access or WebGPU support. */
#define LG_TRIANGLE_WGSL \
    "@vertex fn vs(@builtin(vertex_index) i:u32) -> @builtin(position) vec4f {" \
    " let p = array<vec2f,3>(vec2f(-0.75,-0.75), vec2f(0.75,-0.75), vec2f(0,0.75));" \
    " return vec4f(p[i], 0., 1.); }" \
    "@fragment fn fs() -> @location(0) vec4f { return vec4f(1., 0., 0., 1.); }"

#define LG_VERTEX_WGSL \
    "struct Out { @builtin(position) pos: vec4f, @location(0) color: vec4f }" \
    "@vertex fn vs(@location(0) p: vec2f, @location(1) c: vec4f) -> Out {" \
    " return Out(vec4f(p, 0., 1.), c); }" \
    "@fragment fn fs(in: Out) -> @location(0) vec4f { return in.color; }"

#endif
