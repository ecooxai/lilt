#ifndef LILT_GPU_WEB_WIRE_H
#define LILT_GPU_WEB_WIRE_H
#include "gpu.h"
/* Test-only, same-ABI, fixed-size, declarative WebGPU draw. No URL, handle,
 * executable bytes, or shader are accepted. The host validates every field
 * independently after validating the enclosing document/frame envelope. */
typedef struct {
    uint32_t generation,frame,node,width,height,count;
    float clear[4];
    LgVertex vertices[LG_MAX_VERTICES];
} LgWebFrame;
_Static_assert(sizeof(LgVertex)==24,"unexpected vertex ABI");
_Static_assert(sizeof(LgWebFrame)==40+24*LG_MAX_VERTICES,"unexpected command ABI");
#endif
