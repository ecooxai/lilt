#define _GNU_SOURCE
/* Use the exact outer entry controls, limit checks, seccomp filter,
 * pre-input device/network denials and scope of the compact observer.
 * Only the approved test binary can select this different private wire. */
#if !defined(LILT_PINNED_VIEW) || !defined(LILT_PINNED_SESSION) || !defined(LILT_BUNDLE_FRAME) || defined(LILT_V8_OBSERVER) || defined(LILT_TEST_NETWORK)
#error raw synthetic frame target only
#endif
#define main unused_numeric_entry
#include "tests/observer/main.c"
#undef main
#include "view_wire.h"

static uint64_t token;
static unsigned sent,received;
int session_present(unsigned number,unsigned char *rgb){
    if(!token||!rgb||number>=VIEW_FRAMES||number!=sent||number!=received)return 0;
    ViewRecord frame=view(VIEW_FRAME,token,number,VIEW_WIDTH,VIEW_HEIGHT,VIEW_BYTES);
    if(transfer(&frame,sizeof frame,1)||transfer(rgb,VIEW_BYTES,1))return 0;
    sent++;
    return 1;
}
int session_action(unsigned seq,unsigned *x,unsigned *y){
    if(!seq||seq>=VIEW_FRAMES||seq!=sent||received+1!=seq)return 0;
    ViewRecord v;
    if(transfer(&v,sizeof v,0)||!bounded_action(v,token,seq))return 0;
    *x=v.b;*y=v.c;received++;
    return 1;
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 9;
    uint32_t hello[]={OBS_READY,VIEW_VERSION,6855,sizeof(ObserverResult)};
    if(transfer(hello,sizeof hello,1))return 9;
    ViewRecord start;
    if(transfer(&start,sizeof start,0)||!view_match(start,VIEW_START,start.token,0)||
       start.a!=OBS_VERSION||start.b!=6855||start.c!=2)return 8;
    token=start.token;
    ObserverInput in={OBS_MAGIC,OBS_VERSION,6855,2};
    ObserverResult out={.magic=OBS_DONE,.status=OBS_MALFORMED};
    unsigned char data[6855],extra;
    if(transfer(data,sizeof data,0))return 8;
    observe_transcript(data,&in,&out);
    /* A failed frame or trailing action cannot be interpreted as an ACK,
     * proof record, or a reusable guest process. No error strings. */
    if(out.status!=OBS_OK||out.marker!=31||sent!=VIEW_FRAMES||received!=VIEW_FRAMES-1||
       read(0,&extra,1)!=0)return 8;
    return transfer(&out,sizeof out,1)?5:0;
}
