/* No direct access to the input pipe after one checked request. Never
 * display partial frames from a document which did not commit. */
#define _GNU_SOURCE
#define main observer_main_unused
#include "tests/observer/main.c"
#undef main
#include "pipe.h"
guint8 *composed[2];
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 9;
    uint32_t hello[]={OBS_READY,OBS_VERSION,MAX_TRANSCRIPT,MAX_ASSETS};
    if(transfer(hello,sizeof hello,1))return 3;
    Record boot;
    ObserverInput h;
    guint8 a[32],b[32],end;
    if(transfer(&boot,sizeof boot,0)||!match(boot,boot,INIT,0)||!geometry(boot)||
       transfer(&h,sizeof h,0)||!compatible(h)||transfer(a,sizeof a,0))return 3;
    g_autofree guint8 *buf=g_try_malloc(h.bytes);
    if(!buf||transfer(buf,h.bytes,0)||read(0,&end,1)!=0||
       !envelope(h,buf)||!fingerprint(h,buf,b)||memcmp(a,b,sizeof a))return 3;
    ObserverResult r={.magic=OBS_DONE,.status=OBS_MALFORMED};
    observe_transcript(buf,&h,&r);
    g_clear_pointer(&buf,g_free);
    unsigned frames=r.accepted?2:1;
#ifdef LILT_PARTIAL_SURFACE
    int complete=source_counts(r.candidates,r.accepted,r.missing,r.denied);
#else
    int complete=!r.denied&&!r.missing&&r.candidates==r.accepted;
#endif
    if(r.magic!=OBS_DONE||r.status!=OBS_OK||!complete||r.commit_stage||
       !aggregate_bounds(r.accepted,r.attempted,r.faults,
           r.mutations,frames,r.entry_nodes,r.video_nodes,r.link_nodes)||
       !composed[0]||!!composed[1]!=!!r.accepted||(r.accepted&&(r.marker&7)!=7)){
        Record refused=rec(boot,REFUSED,0,0,0,0,0);
        return transfer(&refused,sizeof refused,1)?5:4;
    }
#ifdef LILT_PARTIAL_SURFACE
    Record sources=rec(boot,SOURCES,0,r.candidates,r.accepted,r.missing,r.denied);
    if(transfer(&sources,sizeof sources,1))return 5;
#endif
    Record info=rec(boot,COUNTS,0,r.accepted,r.attempted,r.faults,r.mutations);
    Record state=rec(boot,PHASES,0,frames,r.entry_nodes,r.video_nodes,r.link_nodes);
    if(transfer(&info,sizeof info,1)||transfer(&state,sizeof state,1))return 5;
    for(unsigned i=0;i<frames;i++){
        Record frame=rec(boot,FRAME,i,SW,SH,SS,SN);
        if(transfer(&frame,sizeof frame,1)||transfer(composed[i],SN,1))return 5;
        g_clear_pointer(&composed[i],g_free);
    }
    Record done=rec(boot,DONE,frames,0,0,0,0);
    return transfer(&done,sizeof done,1)?5:0;
}
