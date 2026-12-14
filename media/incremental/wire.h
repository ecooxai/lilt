#ifndef LILT_PROGRESS_WIRE_H
#define LILT_PROGRESS_WIRE_H
#include <stdint.h>

/* Same-build, same-machine byte records, never a document/network format. */
enum {
    LP_REQUEST=1, LP_FRAME, LP_PCM, LP_END,
    LP_INPUT=4*1024*1024, LP_QUEUE=128*1024,
    LP_WIDTH=1280, LP_HEIGHT=720, LP_BPP=4, LP_FRAME_BYTES=LP_WIDTH*LP_HEIGHT*LP_BPP,
    LP_HZ=24000, LP_SAMPLES=8192, LP_SECONDS=60, LP_MAX_FRAMES=3600,
    LP_MAX_PACKETS=16384
};
typedef struct {
    uint32_t kind, size, a, b;
    int64_t pts_us;
} LPHeader;
_Static_assert(sizeof(LPHeader)==24,"unexpected record layout");
#endif
