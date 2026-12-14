#ifndef LILT_SYNTHETIC_VIEW_WIRE
#define LILT_SYNTHETIC_VIEW_WIRE
/* Private test protocol; no strings, handles, compressed images, clipboard,
 * capture, credentials, URLs, timers, live network or general key events. */
#include <stdint.h>
#include <stddef.h>
enum {
    VIEW_VERSION=0x00010001U,
    VIEW_START=0x53544131U,
    VIEW_FRAME=0x46524131U,
    VIEW_ACTION=0x41435431U,
    VIEW_CONNECT=0x434f4e31U,
    VIEW_ACK=0x41434b31U,
    VIEW_END=0x454e4431U,
    VIEW_FOCUS=0x464f4331U,
    VIEW_TAP=1,VIEW_HIDE=2,VIEW_SHOW=3,
    VIEW_WIDTH=800,VIEW_HEIGHT=600,VIEW_FRAMES=6,
    VIEW_BYTES=VIEW_WIDTH*VIEW_HEIGHT*3
};
typedef struct {
    uint32_t magic,version;
    uint64_t token; /* one per process pair; never part of the DOM or script */
    uint32_t number,a,b,c;
} ViewRecord;
_Static_assert(sizeof(ViewRecord)==32,"unexpected view frame");
static inline ViewRecord view(uint32_t magic,uint64_t nonce,unsigned n,unsigned a,unsigned b,unsigned c){
    return (ViewRecord){magic,VIEW_VERSION,nonce,n,a,b,c};
}
static inline int view_match(ViewRecord v,uint32_t magic,uint64_t nonce,unsigned n){
    return nonce && v.token==nonce && v.magic==magic && v.version==VIEW_VERSION && v.number==n;
}
static inline int bounded_action(ViewRecord v,uint64_t token,unsigned n){
    if(!n||n>=VIEW_FRAMES||!view_match(v,VIEW_ACTION,token,n))return 0;
    if(n==2||n==3)return v.a==(n==2?VIEW_HIDE:VIEW_SHOW)&&!v.b&&!v.c;
    /* The protocol transports one declared control point, not coordinates
     * from unrelated windows or a general-purpose input stream. */
    return v.a==VIEW_TAP&&v.b==640&&v.c==509;
}
#endif
