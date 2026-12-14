#ifndef LILT_SCRIPT_WIRE_H
#define LILT_SCRIPT_WIRE_H
/* Host and isolated interpreter share a fixed, bounded native-endian ABI. */
#include <stdint.h>
#include <string.h>
static inline int script_data_name(const char *key){
    if(strncmp(key,"data-",5)&&strncmp(key,"aria-",5)&&strcmp(key,"title")&&strcmp(key,"role"))return 0;
    for(const char *c=key;*c;c++)if(!((*c>='a'&&*c<='z')||(*c>='0'&&*c<='9')||*c=='-'||*c=='_'||*c=='.'))return 0;
    return 1;
}
#include "script_action.h"
#define SCRIPT_ABI 0x4c4c0016U
enum { SCRIPT_CLIP_PARTS=64, SCRIPT_CLIP_MAX=4*1024*1024 };
typedef struct {
    uint32_t bytes,count,node,pieces[SCRIPT_CLIP_PARTS];
    char mime[256];
} ScriptClip;
typedef struct {uint64_t document_id;uint32_t abi,sequence,target,event,sources;ScriptPlayback playback;char value[SCRIPT_VALUE];} ScriptAction;
#define ORIGINAL_ROOT UINT32_MAX
#define DETACHED (UINT32_MAX-1)
enum { NODES=256, PROGRAM=131072, SCRIPT_LIMIT=24, TITLE=1024, TEXT=2048, INLINE_CSS=1024 };
enum { EXTRA_ATTRS=6, SCRIPT_MAX_WAIT=60000, SCRIPT_ERRORS=16 };
enum { CLASSIC_SYNC, CLASSIC_ASYNC, CLASSIC_DEFER, MODULE_ENTRY, MODULE_ASYNC, MODULE_PRELOAD };
typedef struct {uint8_t kind;char url[1024];} ProgramInfo;
typedef struct {char name[48],value[192];uint8_t present;} JAttr;
typedef struct {
    uint32_t index,parent,order,present;
    JAttr attrs[EXTRA_ATTRS];
    double x,y,w,h,cw,ch;
    char name[64], id[128], classes[256], media[128];
    char text[TEXT], style[INLINE_CSS];
    uint8_t field,checked,virtual_frame;
    char initial[256];
} JNode;
typedef struct {
    uint64_t document_id;
    char origin[320],address[8193];
    uint32_t abi,count,scripts,timer_ms,mse_allowed;
    uint32_t hidden,visibility_listener,faults;
    uint32_t media_action,progressive,prefix_offset,prefix_bytes,audio_offset,audio_bytes;
    int64_t media_seek_us;
    ScriptClip clip,audio;
    ScriptLog log;
    uint32_t offsets[SCRIPT_LIMIT+1];
    char title[TITLE],agent[513],onload[1024];
    JNode nodes[NODES];
    char code[PROGRAM];
    ProgramInfo source[SCRIPT_LIMIT];
} ScriptPage;
#endif
