#ifndef LILT_GPU_HOST_H
#define LILT_GPU_HOST_H

/* C11 host broker only. No wgpu-native headers or library needed here.
 * Do not execute these blocking calls in an interpreter or GTK thread.
 * Keep tools_dir (absolute path to trusted build/gpu), mode and token
 * generation on the host. The deadline is 2 s per worker, including startup. */
#include "gpu.h"

#define LG_WIRE_SIDE 1024u
#define LG_WIRE_MAX_RGBA (LG_WIRE_SIDE * LG_WIRE_SIDE * 4u)

typedef struct {
    LgMode mode;
    uint32_t max_texture_2d, max_bind_groups;
    uint64_t max_buffer_size;
} LgCaps;

/* generation != 0 identifies a document; frame != 0 identifies a submit.
 * A fresh worker performs each request and inherits no JS objects. */
LgStatus lg_host_query(const char *tools_dir, LgMode mode,
                       uint32_t generation, LgCaps *out);

/* Top-to-bottom tightly packed rgba8unorm; premultiplied [0,1] RGBA
 * (r,g,b <= a), no blending. Nonindexed triangles in clip space [-1,1]
 * with +Y up. Zero count = clear only; otherwise 3..4095 multiple of 3.
 * A failed submission leaves output untouched, never a partial frame. */
LgStatus lg_host_submit(const char *tools_dir, LgMode mode,
                        uint32_t generation, uint32_t frame,
                        uint32_t width, uint32_t height, const float clear[4],
                        const LgVertex *vertices, size_t count,
                        void *pixels, size_t capacity);

#endif
