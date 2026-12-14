/* v5 viewer and synthetic admission: .invalid only. The separate
 * LILT_WATCH_METADATA build accepts one document identity and cannot
 * evaluate or paint. No URI, DOM or source leaves the envelope via the
 * control lane. All fields have native endianness on one machine. */
#ifndef LILT_PRESENT_PIPE_H
#define LILT_PRESENT_PIPE_H
#include "../wire.h"
#include "tests/observer/observe.h"
#include <glib.h>
#include <string.h>
enum { COUNTS=56, PHASES, REFUSED, DISPLAY_DUE_US=275000 };
#ifdef LILT_WATCH_METADATA
#if !defined(LILT_ADMISSION_ONLY) || !defined(LILT_LAYOUT_PROOF) || defined(LILT_TEST_NETWORK)
#error the watch-only admission target must not support scripts, pixels or subrequests
#endif
#include "tests/isolated/targets.h"
#define INERT_PAGE (pages[0])
#else
#define INERT_PAGE "https://lilt.invalid/manual"
#endif
#define INERT_BASE "https://lilt.invalid/"
/* Keep the small presentation gate conservative: the renderer has a
 * separate hard limit on errors as well as this per-program bound. */
static inline int aggregate_bounds(unsigned scripts,unsigned attempts,unsigned errors,
        unsigned changes,unsigned frames,unsigned original,unsigned videos,unsigned links){
    return scripts<=SCRIPT_LIMIT&&attempts==scripts&&errors<=attempts&&errors<=SCRIPT_ERRORS&&
        changes<=WIRE_NODES&&original<=WIRE_NODES&&videos<=65536&&links<=65536&&
        (scripts?(frames==2&&original):(frames==1&&!errors&&!changes&&!original));
}
static inline int compatible(ObserverInput h){
#ifdef LILT_WATCH_METADATA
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
#endif
