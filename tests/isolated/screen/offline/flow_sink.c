/* Private compatibility experiment. This binary has neither a viewer nor
 * a transport. It validates the complete document/tag/asset authorization
 * table before executing. Both in-memory rasters are discarded in the
 * guest. The sole extra field is a finite first-failure disposition. */
#define _GNU_SOURCE
#if !defined(LILT_BOUND_SURFACE) || !defined(LILT_SEALED_HEALTH) || \
    defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER)
#error disconnected trace build only
#endif
#define main observer_main_unused
#include "tests/observer/main.c"
#undef main
#include "pipe.h"

guint8 *composed[2];
Seal active_seal;

static int complete(const ObserverResult *r){
    return r->magic==OBS_DONE&&r->status==OBS_OK&&
        source_counts(r->candidates,r->accepted,r->missing,r->denied)&&
        aggregate_bounds(r->accepted,r->attempted,r->faults,r->mutations,
                         2,r->entry_nodes,r->video_nodes,r->link_nodes)&&
        !(r->marker&~31u)&&(r->marker&7)==7&&!r->commit_stage&&
        composed[0]&&composed[1]&&r->issue_kind<=63&&
        r->issue_index<=r->attempted&&(!!r->issue_kind==!!r->issue_index);
}
#ifdef LILT_BOOT_ORDER
#include "boot_pins.h"
extern uint32_t boot_phase_words[5];
extern int boot_report_ok;
static int boot_fixture(void){
    for(guint i=0;i<G_N_ELEMENTS(boot_pins);i++)
        if(!memcmp(active_seal.transcript_hash,boot_pins[i],32))return 1;
    return 0;
}
#else
static unsigned first_only(const ObserverResult *r){
    const unsigned pair=(r->issue_kind<<8)|r->issue_index;
    const unsigned word=r->reports[0],edge=word>>24,origin=(word>>16)&255;
    if(r->issue_kind!=25||(word&65535)!=pair||
       edge<45||edge>54||!origin||origin>240)return pair;
    return word;
}
#endif
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 9;
    uint32_t hello[]={OBS_READY,OBS_VERSION,MAX_TRANSCRIPT,sizeof(ObserverResult)};
    if(transfer(hello,sizeof hello,1))return 9;
    ObserverInput h;
    guint8 more;
    ObserverResult reply={.magic=OBS_DONE,.status=OBS_REJECTED};
    if(transfer(&h,sizeof h,0)||!compatible(h))return 3;
    g_autofree guint8 *body=g_try_malloc(h.bytes);
    if(!body||transfer(body,h.bytes,0)||transfer(&active_seal,sizeof active_seal,0)||
       read(0,&more,1)!=0)return 3;
    if(bound_transcript(h,body,&active_seal)
#ifdef LILT_BOOT_ORDER
       &&boot_fixture()
#endif
    ){
        ObserverResult r={.magic=OBS_DONE,.status=OBS_MALFORMED};
        observe_transcript(body,&h,&r);
        if(complete(&r)
#ifdef LILT_BOOT_ORDER
           &&boot_report_ok
#endif
        ){
            reply=r;
            memset(reply.reports,0,sizeof reply.reports);
#ifdef LILT_BOOT_ORDER
            reply.reports[0]=(r.issue_kind<<8)|r.issue_index;
            memcpy(reply.reports+1,boot_phase_words,sizeof boot_phase_words);
#else
            reply.reports[0]=first_only(&r);
#endif
        }
    }
    g_clear_pointer(&composed[0],g_free);
    g_clear_pointer(&composed[1],g_free);
    return transfer(&reply,sizeof reply,1)?5:0;
}
