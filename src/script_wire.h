#ifndef LILT_SCRIPT_WIRE_H
#define LILT_SCRIPT_WIRE_H
/* Host and isolated interpreter share a fixed, bounded native-endian ABI. */
#include <stdint.h>
enum { NODES=256, PROGRAM=131072, SCRIPT_LIMIT=24, TITLE=512, TEXT=2048, INLINE_CSS=1024 };
typedef struct {
    uint32_t index;
    char name[64], id[128], classes[256];
    char text[TEXT], style[INLINE_CSS];
} JNode;
typedef struct {
    uint32_t count, scripts;
    uint32_t offsets[SCRIPT_LIMIT+1];
    char title[TITLE],agent[513];
    JNode nodes[NODES];
    char code[PROGRAM];
} ScriptPage;
#endif

