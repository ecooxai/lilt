#ifndef LILT_GPU_WIRE_H
#define LILT_GPU_WIRE_H
#include "host.h"
#include <float.h>
#include <string.h>

/* Internal ABI: fixed LITTLE-ENDIAN x86_64 only. Every wire byte belongs
 * to a field; no pointers, variable strings, paths, driver IDs or shader text. */
#if !defined(__linux__) || !defined(__x86_64__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "The private GPU broker requires little-endian x86-64 Linux"
#endif
#define LG_REQ 0x5550474cu /* LGPU */
#define LG_REP 0x5250474cu /* LGPR */
#define LG_VERSION 1u
enum { LG_QUERY=1, LG_SUBMIT=2, LG_PROFILE_VERTEX=1 };
typedef struct {
    uint32_t magic, version, operation, generation, frame, bytes;
    uint32_t width, height, count, profile;
    float clear[4];
    uint32_t reserved[2];
} LgRequest;

typedef struct {
    uint32_t magic, version, operation, generation, frame, bytes, status, kind;
    uint32_t width, height, max_texture_2d, max_bind_groups;
    uint64_t max_buffer_size;
    uint32_t reserved[2];
} LgReply;

_Static_assert(sizeof(float) == 4 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128 &&
               sizeof(LgVertex) == 24 && offsetof(LgVertex,rgba) == 8 &&
               sizeof(LgRequest) == 64 && sizeof(LgReply) == 64, "unexpected GPU ABI");

/* Comparisons reject infinity and NaN; never build this code with fast-math. */
#ifdef __FAST_MATH__
#error "GPU wire validation requires IEEE comparisons"
#endif
static inline int lg_color_ok(const float c[4]) {
    if (!(c[3] >= 0 && c[3] <= 1)) return 0;
    for (int i = 0; i < 3; ++i)
        if (!(c[i] >= 0 && c[i] <= c[3])) return 0;
    return 1;
}
static inline int lg_header_ok(const LgRequest *r) {
    if (r->magic != LG_REQ || r->version != LG_VERSION || !r->generation ||
        r->reserved[0] || r->reserved[1]) return 0;
    if (r->operation == LG_QUERY) {
        LgRequest query = {.magic=LG_REQ, .version=LG_VERSION,
                           .operation=LG_QUERY, .generation=r->generation};
        return memcmp(r,&query,sizeof query) == 0;
    }
    return r->operation == LG_SUBMIT && r->frame && r->width && r->height &&
           r->width <= LG_WIRE_SIDE && r->height <= LG_WIRE_SIDE &&
           r->count <= LG_MAX_VERTICES && r->count % 3 == 0 &&
           r->bytes == r->count * sizeof(LgVertex) &&
           r->profile == (r->count ? LG_PROFILE_VERTEX : 0) && lg_color_ok(r->clear);
}
static inline int lg_vertices_ok(const LgRequest *r, const LgVertex *v) {
    if (r->count && !v) return 0;
    for (uint32_t i = 0; i < r->count; ++i)
        if (!(v[i].x >= -1 && v[i].x <= 1 && v[i].y >= -1 && v[i].y <= 1) ||
            !lg_color_ok(v[i].rgba)) return 0;
    return 1;
}
#endif
