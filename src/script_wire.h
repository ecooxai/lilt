#ifndef LILT_SCRIPT_WIRE_H
#define LILT_SCRIPT_WIRE_H
/* Host and isolated interpreter share a fixed, bounded native-endian ABI. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
static inline int script_data_name(const char *key){
    if(strncmp(key,"data-",5)&&strncmp(key,"aria-",5)&&strcmp(key,"title")&&strcmp(key,"role"))return 0;
    for(const char *c=key;*c;c++)if(!((*c>='a'&&*c<='z')||(*c>='0'&&*c<='9')||*c=='-'||*c=='_'||*c=='.'))return 0;
    return 1;
}
/* Keep presentation-only media attributes separate from URL, source and
 * permission state. This is the shared host/worker write allowlist. */
static inline int script_presentation(const char *tag,const char *key){
#ifdef LILT_LOCAL_WEBGPU
    if(!strcmp(tag,"canvas")&&(!strcmp(key,"width")||!strcmp(key,"height")))return 1;
#endif
    return script_data_name(key)||(!strcmp(tag,"video")&&
           (!strcmp(key,"width")||!strcmp(key,"height")||!strcmp(key,"controls")||!strcmp(key,"playsinline")));
}
#include "script_action.h"
#include "media_query.h"
#include "capture_constants.h"
#ifdef LILT_LOCAL_WEBGPU
#include "../gpu/web_wire.h"
#define SCRIPT_ABI 0x4c475007U
#else
#define SCRIPT_ABI 0x4c4c0023U
#endif
/* No data-driven policy relaxation: this feature is absent in the
 * network fixtures, remote observers, and GPU lab, independent of input. */
#if !defined(LILT_TEST_NETWORK) && !defined(LILT_ISOLATED_ENTRY) && !defined(LILT_ENTRY_FRAME) && !defined(LILT_BUNDLE_FRAME) && !defined(LILT_LOCAL_WEBGPU) && !defined(LILT_OBSERVER)
#define LILT_FILE_CLASSIC 1
#else
#define LILT_FILE_CLASSIC 0
#endif
/* Explicit pre-document negotiation. This couples our own two executables;
 * it is a version/ordering check, not attestation of an unknown binary. */
enum { SCRIPT_READY=0x52445931, SCRIPT_INTERACTIVE=1, SCRIPT_FIXTURE=2 };
typedef struct { uint32_t magic,abi,mode,capacity; } ScriptReady;
enum { FRAME_DOCUMENT=1, FRAME_INITIAL, FRAME_ACTION };
enum { SCRIPT_CLIP_PARTS=64, SCRIPT_CLIP_MAX=4*1024*1024 };
typedef struct {
    /* node is a frame-relative index, never an index in the native DOM. */
    uint32_t bytes,count,node,pieces[SCRIPT_CLIP_PARTS];
    char mime[256];
} ScriptClip;
/* Layout is unidirectional. The host supplies a fresh set of boxes only for
 * a coalesced layout action. Any echoed coordinates are ignored by GTK. */
enum { BOX_METRICS=1, BOX_RESIZE=2, BOX_INTERSECTION=4, BOX_SCROLL=8, BOX_INITIAL=16,
       BOX_OBSERVED=14, BOX_FLAGS=31 };
/* Only finite presentation values cross the style boundary. In particular,
 * keep input text, URL-valued CSS, font paths and document data out. */
enum { ST_NONE=1, ST_BLOCK, ST_INLINE, ST_INLINE_BLOCK, ST_LIST, ST_FLEX, ST_INLINE_FLEX,
       ST_CONTENTS, ST_TABLE, ST_COLUMNS, ST_COLUMN, ST_GROUP, ST_ROW, ST_CELL, ST_CAPTION,
       ST_INLINE_TABLE, ST_FLOW_ROOT, ST_END };
enum { ST_INVISIBLE=1, ST_BORDER_BOX=2, ST_TOP=4, ST_LEFT=8, ST_BOLD=16, ST_ITALIC=32,
       ST_LINE=64, ST_CENTER=128, ST_PRE=256, ST_NOWRAP=512, ST_UNDERLINE=1024,
       ST_VERTICAL=2048, ST_VERTICAL_LTR=4096, ST_ALL=8191 };
enum { VAL_WIDTH, VAL_HEIGHT, VAL_FONT, VAL_LINE, VAL_OPACITY, VAL_TOP, VAL_LEFT, VAL_SPACING,
       VAL_INDENT, VAL_RADIUS, VAL_MARGIN, VAL_PADDING=VAL_MARGIN+4, VAL_BORDER=VAL_PADDING+4, VAL_END=VAL_BORDER+4 };
typedef struct {
    uint32_t color,bg,bits;
    uint8_t display,position,overflow,transform;
    float values[VAL_END];
} ScriptStyle;
static inline int style_valid(ScriptStyle s){
    for(int i=0;i<VAL_END;i++)if(!isfinite(s.values[i])||fabs(s.values[i])>8388608)return 0;
    return s.display<ST_END&&s.position<=3&&s.overflow<=4&&s.transform<=3&&!(s.bits&~ST_ALL)&&
           s.values[VAL_OPACITY]>=0&&s.values[VAL_OPACITY]<=1;
}
typedef struct {
    double x,y,w,h,cw,ch,iw,ih,dx,dy,bx,by;
    uint32_t present,clip;
    ScriptStyle resolved;
} ScriptBox;
static inline int layout_valid(ScriptBox b){
    const double dim[]={b.x,b.y,b.w,b.h,b.cw,b.ch,b.iw,b.ih,b.dx,b.dy,b.bx,b.by};
    for(int i=0;i<12;i++)if(!isfinite(dim[i])||fabs(dim[i])>8388608||(i>1&&dim[i]<0))return 0;
    return style_valid(b.resolved)&&b.present<=1&&b.clip<=2&&b.cw+b.bx<=b.w+.001&&b.ch+b.by<=b.h+.001&&
           b.iw<=b.cw+.001&&b.ih<=b.ch+.001;
}
typedef struct {
    uint64_t document_id;
    uint32_t abi,sequence,target,event,sources,boxes;
    MediaViewport viewport;
    double scroll;
    ScriptPlayback playback;
    char value[SCRIPT_VALUE];
} ScriptAction;
#define ORIGINAL_ROOT UINT32_MAX
#define DETACHED (UINT32_MAX-1)
/* Limits, not reservations. Source bytes and descriptors never appear
 * inside a ScriptPage, preserving a lean DOM-only reply for every action. */
#ifdef LILT_BUNDLE_FRAME
enum { PROGRAM=12*1024*1024 };
#else
enum { PROGRAM=4*1024*1024 };
#endif
/* Preserve the resource limit of 256 drawable/runtime nodes. Only the
 * worker uses the additional space for non-rendering authorized scripts.
 * These records cannot increase the number of nodes on the wire. */
enum { WIRE_NODES=256, SCRIPT_LIMIT=96, NODES=WIRE_NODES+SCRIPT_LIMIT,
       TITLE=1024, TEXT=2048, INLINE_CSS=1024 };
enum { EXTRA_ATTRS=6, SCRIPT_MAX_WAIT=60000, SCRIPT_ERRORS=16 };
enum { CLASSIC_SYNC, CLASSIC_ASYNC, CLASSIC_DEFER, MODULE_ENTRY, MODULE_ASYNC, MODULE_PRELOAD, SCRIPT_INERT };
/* Do not copy a nonce, executable text or arbitrary attributes as metadata.
 * The source catalog is immutable. The worker projects a distinct mutable
 * script element; changing its properties cannot change a program's bytes. */
enum { PS_SRC=1, PS_TYPE=2, PS_INTEGRITY=4, PS_CROSSORIGIN=8,
       PS_ASYNC=16, PS_DEFER=32, PS_ID=64, PS_CLASS=128,
       PS_PRIORITY=256, PS_REFERRER=512, PS_CHARSET=1024, PS_NOMODULE=2048, PS_KNOWN=4095 };
typedef struct {
    uint8_t kind;
    uint16_t bits;
    uint32_t order,parent;
    char url[1024],id[128],classes[256],source[1024],type[96],integrity[192],crossorigin[32];
    char priority[32],referrer[64],charset[48];
} ProgramInfo;
#ifdef LILT_OFFLINE_SURFACE
/* Non-code parser entries share the bounded ordered queue, but have no
 * source URL, fetch, module slot, script turn or nonce exemption for code. */
#include <strings.h>
enum { SCRIPT_STATE=SCRIPT_INERT+1, STATE_ITEM=256*1024, STATE_TOTAL=512*1024 };
static inline int state_type(const char *type){
    type+=strspn(type," \t\r\n\f");
    size_t n=strcspn(type," \t\r\n\f");
    if(type[n+strspn(type+n," \t\r\n\f")])return 0;
    return (n==16&&!strncasecmp(type,"application/json",16))||
           (n==19&&!strncasecmp(type,"application/ld+json",19));
}
#endif
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
#if defined(LILT_OFFLINE_PAIR) && (!defined(LILT_ENTRY_FRAME) || defined(LILT_TEST_NETWORK) || \
    defined(LILT_BUNDLE_FRAME) || defined(LILT_LOCAL_WEBGPU) || defined(LILT_V8_OBSERVER) || defined(LILT_V8))
#error Offline pairs have their own disconnected private QuickJS image
#endif
/* A blocked parser node carries metadata only, never even an empty
 * executable interval. Keep the private protocol separate from the
 * nominal inert and offline-state entries. */
enum { SCRIPT_DESCRIPTOR=SCRIPT_INERT+2 };
#endif
static inline int program_valid(const ProgramInfo *s,unsigned n,unsigned previous){
#ifdef LILT_OFFLINE_SURFACE
#ifdef LILT_OFFLINE_PAIR
    /* Only the signed offline comparison can carry both a withheld
     * external slot and authorized inline JSON. Neither has a VM turn. */
    if(s->kind==SCRIPT_DESCRIPTOR){
        if(*s->url||!(s->bits&PS_SRC)||!*s->source||s->type[sizeof s->type-1]||
           state_type(s->type))return 0;
    }else
#endif
    if(s->kind>SCRIPT_STATE||s->type[sizeof s->type-1]||
       (s->kind==SCRIPT_STATE)!=state_type(s->type))return 0;
    if(s->kind==SCRIPT_STATE&&(!(s->bits&PS_TYPE)||(s->bits&(PS_SRC|PS_NOMODULE))||
       *s->source||*s->url))return 0;
    return s->order>previous && s->order<100000 &&
#elif defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
    if(s->kind==SCRIPT_DESCRIPTOR){
        if(*s->url||(!(s->bits&PS_SRC)&&*s->source))return 0;
    }else if(s->kind>SCRIPT_INERT)return 0;
    return s->order>previous && s->order<100000 &&
#else
    return s->kind<=SCRIPT_INERT && s->order>previous && s->order<100000 &&
#endif
        (s->parent==ORIGINAL_ROOT || s->parent<n) &&
        !s->url[sizeof s->url-1] && !s->id[sizeof s->id-1] && !s->classes[sizeof s->classes-1] &&
        !s->source[sizeof s->source-1] && !s->type[sizeof s->type-1] &&
        !s->integrity[sizeof s->integrity-1] && !s->crossorigin[sizeof s->crossorigin-1] &&
        !s->priority[sizeof s->priority-1] && !s->referrer[sizeof s->referrer-1] &&
        !s->charset[sizeof s->charset-1] && !(s->bits&~PS_KNOWN) &&
        (s->kind!=MODULE_PRELOAD||*s->url) &&
        (s->kind!=SCRIPT_INERT||((s->bits&PS_NOMODULE)&&!(s->bits&PS_SRC)&&!*s->url));
}
typedef struct {char name[48],value[192];uint8_t present;} JAttr;
typedef struct {
    uint32_t index,parent,order,present;
    JAttr attrs[EXTRA_ATTRS];
    ScriptBox box;
    char name[64], id[128], classes[256], media[128];
    char text[TEXT], style[INLINE_CSS];
    uint8_t field,checked,virtual_frame;
    char initial[256];
} JNode;
typedef struct {
    uint64_t document_id;
    char origin[320],address[8193];
    uint32_t abi,frame_kind,frame_sequence,frame_bytes;
    uint32_t count,scripts,timer_ms,mse_allowed;
    uint32_t hidden,visibility_listener,resize_listener,layout_watch,faults;
    MediaViewport viewport;
    uint32_t capture_allowed,capture_all,local_inputs,local_inline;
    uint32_t media_action,progressive,prefix_offset,prefix_bytes,audio_offset,audio_bytes;
    int64_t media_seek_us;
    ScriptClip clip,audio;
    ScriptLog log;
    uint32_t offsets[SCRIPT_LIMIT+1];
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
    /* Header checked before reading any variable-length payload; metadata
     * must independently agree with each omitted source on both peers. */
    uint8_t descriptor[SCRIPT_LIMIT];
#endif
    char title[TITLE],agent[513],onload[1024];
#ifdef LILT_LOCAL_WEBGPU
    /* Incompatible with all production and network protocols. The caller
     * offers a previously probed adapter; the worker may return a drawing. */
    uint32_t web_generation,web_mode;
    LgWebFrame web_output;
#endif
    JNode nodes[NODES];
} ScriptPage;

/* Each envelope describes only the serialized DOM payload. Byte streams for
 * each media track are validated separately and only after identity + sequence.
 * A document has node records, code bytes and source descriptors. Replies
 * never echo the code or unused records. Check sizes before any variable read. */
#define SCRIPT_HEADER offsetof(ScriptPage,nodes)
static inline ScriptReady ready_for(int interactive){
    unsigned mode=interactive?SCRIPT_INTERACTIVE:0;
#ifdef LILT_TEST_NETWORK
    mode|=SCRIPT_FIXTURE|8u; /* private descriptor-aware wire */
#endif
#ifdef LILT_LOCAL_WEBGPU
    mode|=4u;
#endif
    return (ScriptReady){SCRIPT_READY,SCRIPT_ABI,mode,sizeof(ScriptPage)};
}
static inline int ready_match(const ScriptReady *r,int interactive){
    ScriptReady wanted=ready_for(interactive);
    return r->magic==wanted.magic&&r->abi==wanted.abi&&r->mode==wanted.mode&&r->capacity==wanted.capacity;
}
static inline size_t wire_size(const ScriptPage *p,uint32_t kind){
    if(!viewport_valid(p->viewport)||p->count>WIRE_NODES||p->scripts>SCRIPT_LIMIT||p->offsets[0]!=0)return 0;
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
    for(uint32_t i=0;i<SCRIPT_LIMIT;i++){
        if(i>=p->scripts){if(p->descriptor[i])return 0;continue;}
        uint32_t lo=p->offsets[i],hi=p->offsets[i+1];
        if(hi<lo||hi>PROGRAM||p->descriptor[i]!=(hi==lo))return 0;
    }
    if(p->scripts&&!p->offsets[p->scripts])return 0;
#else
    for(uint32_t i=0;i<p->scripts;i++)
        if(p->offsets[i+1]<=p->offsets[i]||p->offsets[i+1]>PROGRAM)return 0;
#endif
    size_t n=SCRIPT_HEADER+(size_t)p->count*sizeof(JNode);
    if(kind==FRAME_DOCUMENT)return n+p->offsets[p->scripts]+p->scripts*sizeof(ProgramInfo);
    return kind==FRAME_INITIAL||kind==FRAME_ACTION?n:0;
}
static inline int wire_identify(const ScriptPage *p,uint32_t kind,uint64_t doc,uint32_t seq){
    if(!doc||p->document_id!=doc||p->abi!=SCRIPT_ABI||p->frame_kind!=kind||
       p->frame_sequence!=seq||seq>SCRIPT_ACTIONS||(kind==FRAME_ACTION)!=(seq!=0))return 0;
    return p->frame_bytes&&p->frame_bytes==wire_size(p,kind);
}
static inline int wire_seal(ScriptPage *p,uint32_t kind,uint32_t seq){
    p->frame_kind=kind;p->frame_sequence=seq;
    p->frame_bytes=(uint32_t)wire_size(p,kind);
    return wire_identify(p,kind,p->document_id,seq);
}
#endif
