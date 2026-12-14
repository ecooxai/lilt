/* Each profile has one fixed identity. The admission and still builds
 * have no VM. The separate bound build also requires a complete grant
 * table with no missing approved assets. No variant here acquires URLs.
 * No URI, DOM or source leaves via the control lane.
 * Fields have native endianness on one machine. */
#ifndef LILT_PRESENT_PIPE_H
#define LILT_PRESENT_PIPE_H
#include "../wire.h"
#include "tests/observer/observe.h"
#include <glib.h>
#include <string.h>
enum { COUNTS=56, PHASES, REFUSED, SOURCES, DISPLAY_DUE_US=275000 };
#if defined(LILT_BOUND_SURFACE) && !defined(LILT_PARTIAL_SURFACE)
#error a bound assembly always rechecks every disposition
#endif
#ifdef LILT_PARTIAL_SURFACE
#if !defined(LILT_OFFLINE_SURFACE) || !defined(LILT_ENTRY_FRAME) || !defined(LILT_BUNDLE_FRAME) || \
    defined(LILT_SEALED_STILL) || defined(LILT_WATCH_METADATA) || defined(LILT_ADMISSION_ONLY) || \
    defined(LILT_LAYOUT_PROOF) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER) || \
    defined(LILT_LOCAL_WEBGPU) || defined(LILT_MEDIA_ISOLATED)
#error partial source controls are restricted to the disconnected consumer
#endif
static inline int source_counts(unsigned total,unsigned allowed,unsigned absent,unsigned denied){
#ifdef LILT_BOUND_SURFACE
    if(absent)return 0; /* Every eligible external entry needs a frozen body. */
#endif
    return total&&total<=SCRIPT_LIMIT&&allowed&&allowed<=total&&
           absent<=total&&denied<=total&&total==allowed+absent+denied;
}
#endif
#if defined(LILT_SEALED_STILL)
#if !defined(LILT_OFFLINE_SURFACE) || !defined(LILT_ENTRY_FRAME) || !defined(LILT_BUNDLE_FRAME) || \
    defined(LILT_WATCH_METADATA) || defined(LILT_ADMISSION_ONLY) || defined(LILT_LAYOUT_PROOF) || \
    defined(LILT_TEST_NETWORK)
#error static viewer cannot use any other frame type, device or network
#endif
#endif
#if defined(LILT_WATCH_METADATA) || defined(LILT_SEALED_STILL) || defined(LILT_BOUND_SURFACE)
#ifdef LILT_WATCH_METADATA
#if !defined(LILT_ADMISSION_ONLY) || !defined(LILT_LAYOUT_PROOF) || defined(LILT_TEST_NETWORK)
#error the watch-only admission target must not support scripts, pixels or subrequests
#endif
#endif
#include "tests/isolated/targets.h"
#define INERT_PAGE (pages[0])
#else
#define INERT_PAGE "https://lilt.invalid/manual"
#endif
#ifdef LILT_BOUND_SURFACE
#define INERT_BASE "https://www.youtube.com/"
#else
#define INERT_BASE "https://lilt.invalid/"
#endif
/* Keep the small presentation gate conservative: the renderer has a
 * separate hard limit on errors as well as this per-program bound. */
static inline int aggregate_bounds(unsigned scripts,unsigned attempts,unsigned errors,
        unsigned changes,unsigned frames,unsigned original,unsigned videos,unsigned links){
#ifdef LILT_SEALED_STILL
    return frames==1&&!scripts&&!attempts&&!errors&&!changes&&!original&&!videos&&!links;
#else
    return scripts<=SCRIPT_LIMIT&&attempts==scripts&&errors<=attempts&&errors<=SCRIPT_ERRORS&&
        changes<=WIRE_NODES&&original<=WIRE_NODES&&videos<=65536&&links<=65536&&
        (scripts?(frames==2&&original):(frames==1&&!errors&&!changes&&!original));
#endif
}
static inline int compatible(ObserverInput h){
#ifdef LILT_BOUND_SURFACE
    if(h.count<2)return 0;
#endif
#if defined(LILT_WATCH_METADATA) || defined(LILT_SEALED_STILL)
    if(h.count!=1||h.bytes>2u*1024*1024)return 0;
#endif
    return h.magic==OBS_MAGIC&&h.version==OBS_VERSION&&
           h.count&&h.count<=MAX_ASSETS&&h.bytes>=24u*h.count&&h.bytes<=MAX_TRANSCRIPT;
}
/* Independent length/authority check on inert bytes. Never parse a page,
 * invoke a browser API or act on a response URI in the supervisor. */
static inline int envelope(ObserverInput h,const guint8 *body){
    size_t left=h.bytes;
    for(unsigned i=0;i<h.count;i++){
        guint32 m[6];
        if(left<sizeof m)return 0;
        memcpy(m,body,sizeof m);body+=sizeof m;left-=sizeof m;
        if(m[0]!=200||m[1]||!m[2]||m[2]>512||!m[3]||m[3]>128||m[4]>16384||
           !m[5]||m[5]>(i?8u:2u)*1024*1024)return 0;
        unsigned n=m[2]+m[3]+m[4]+m[5];
        if(n>left)return 0;
        if(!i){
            if(m[2]!=strlen(INERT_PAGE)||memcmp(body,INERT_PAGE,m[2])||
               m[3]!=9||memcmp(body+m[2],"text/html",9)||!m[4])return 0;
        }else{
            if(m[2]<=sizeof INERT_BASE-1||memcmp(body,INERT_BASE,sizeof INERT_BASE-1)||
               !((m[3]==15&&!memcmp(body+m[2],"text/javascript",15))||
                 (m[3]==22&&!memcmp(body+m[2],"application/javascript",22))))return 0;
        }
        body+=n;left-=n;
    }
    return !left;
}
static inline int fingerprint(ObserverInput h,const guint8 *body,guint8 hash[32]){
    g_autoptr(GChecksum) sum=g_checksum_new(G_CHECKSUM_SHA256);
    if(!sum)return 0;
    g_checksum_update(sum,(const guint8 *)&h,sizeof h);g_checksum_update(sum,body,h.bytes);
    gsize length=32;g_checksum_get_digest(sum,hash,&length);
    return length==32;
}
#ifdef LILT_BOUND_SURFACE
#include "binding.h"
#endif
#endif
