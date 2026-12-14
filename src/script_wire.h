#ifndef LILT_SCRIPT_WIRE_H
#define LILT_SCRIPT_WIRE_H
/* Host and isolated interpreter share a fixed, bounded native-endian ABI. */
#include <stdint.h>
#define SCRIPT_ABI 0x4c4c0004U
#define ORIGINAL_ROOT UINT32_MAX
#define DETACHED (UINT32_MAX-1)
enum { NODES=256, PROGRAM=131072, SCRIPT_LIMIT=24, TITLE=1024, TEXT=2048, INLINE_CSS=1024 };
enum { EXTRA_ATTRS=6 };
typedef struct {char name[48],value[192];uint8_t present;} JAttr;
typedef struct {
    uint32_t index,parent,order;
    JAttr attrs[EXTRA_ATTRS];
    double x,y,w,h,cw,ch;
    char name[64], id[128], classes[256], media[128];
    char text[TEXT], style[INLINE_CSS];
} JNode;
typedef struct {
    uint32_t abi,count, scripts;
    uint32_t offsets[SCRIPT_LIMIT+1];
    char title[TITLE],agent[513],onload[1024];
    JNode nodes[NODES];
    char code[PROGRAM];
} ScriptPage;
#endif
