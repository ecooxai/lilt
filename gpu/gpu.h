#ifndef LILT_GPU_H
#define LILT_GPU_H

#include <stddef.h>
#include <stdint.h>

/* C11, one owner thread, one adapter. Zero JS/GTK/V8 dependencies.
 * All operations may wait for a device and belong in a separate worker.
 * Never pass page-supplied shaders or native pointers across the process boundary. */
typedef struct LiltGpu LiltGpu;
typedef enum { LG_HARDWARE = 1, LG_SOFTWARE = 2 } LgMode;
typedef enum { LG_OK, LG_UNAVAILABLE, LG_INVALID, LG_ERROR } LgStatus;

typedef struct {
    LgMode mode;
    char adapter[160], driver[160];
    uint32_t vendor, device, max_texture_2d, max_bind_groups;
    uint64_t max_buffer_size;
} LgInfo;

/* Initialize *out to NULL before use. Failure does not install a device.
 * There is no implicit switch to software or to another graphics API. */
LgStatus lg_open(LgMode mode, LiltGpu **out, LgInfo *info);
void lg_close(LiltGpu *gpu);

/* RGBA8 unorm, top row first, no premultiplication.
 * Programs are pre-selected application resources, not untrusted input. */
typedef enum { LG_CLEAR = 1, LG_TRIANGLE = 2 } LgProgram;
typedef struct {
    uint32_t width, height;
    LgProgram program;
    uint8_t clear[4];
} LgFrame;

LgStatus lg_render(LiltGpu *gpu, const LgFrame *frame, void *rgba,
                   size_t capacity, size_t stride);

/* Optional application-side nonindexed triangle list. The frame must select
 * LG_TRIANGLE; each group of three positions is in [-1,+1] clip space.
 * RGBA lies in [0,1]. Values are borrowed during this call; no blending or depth test. */
typedef struct {
    float x, y;
    float rgba[4];
} LgVertex;

#define LG_MAX_VERTICES 4095u
LgStatus lg_mesh(LiltGpu *gpu, const LgFrame *frame,
                 const LgVertex *vertices, size_t count,
                 void *rgba, size_t capacity, size_t stride);

#endif
