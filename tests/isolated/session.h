/* This is a finite offline session, not public page rendering. Both scripts,
 * the origin, headers, URL and all markup must match one complete synthetic
 * response sequence before parsing. No outside actions or frames. */
#if !defined(LILT_PINNED_SESSION) || !defined(LILT_BUNDLE_FRAME) || defined(LILT_SCAN_FRAME) || defined(LILT_TEST_NETWORK) || defined(LILT_PINNED_PAINT)
#error this profile is for an offline two-script session only
#endif
#include "pinned_surface.h"
static int session_pinned(const guint8 *buf,const ObserverInput *in){
    if(in->count!=2||in->bytes!=6855)return 0;
    g_autofree char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,buf,in->bytes);
    return !g_strcmp0(digest,"7348064b8799a1664193125a4655b86fbc09894161689d8877bf7b7101627c16");
}
#include "surface_pins.h"
#ifdef LILT_PINNED_VIEW
#include "view_wire.h"
extern int session_present(unsigned number,unsigned char *rgb);
extern int session_action(unsigned seq,unsigned *x,unsigned *y);
_Static_assert(VIEW_BYTES==PAINT_WIDTH*PAINT_HEIGHT*3,"visible surface size");
#endif
enum { SESSION_ACTIONS=5 };
/* The observer is one-shot and single-threaded. Keep the original document
 * identity even after advancing the previous frame. Never expose JS handles. */
typedef struct {
    Document *doc;
    ScriptPage *prior;
    Node **published;
    guint64 id;
    guint sent,received,changed;
    int ended;
} OneSession;
static OneSession *current;
static int session_accept(OneSession *s,const ScriptPage *p,size_t bytes){
    static const char *const titles[]={"Waiting","Selected","Suspended","Resumed","Returned","Revisited"};
    _Static_assert(G_N_ELEMENTS(surface_order)==SESSION_ACTIONS+1,"fixture frame count");
    const guint n=s->received;
    if(n>SESSION_ACTIONS||n!=s->sent||bytes<SCRIPT_HEADER||bytes>sizeof *p||
       p->frame_bytes!=bytes||!wire_identify(p,n?FRAME_ACTION:FRAME_INITIAL,s->id,n)||
       p->count!=s->prior->count||p->scripts!=2||p->faults||p->media_action||p->media_seek_us||
       p->audio.bytes||p->clip.bytes||p->prefix_bytes||p->audio_bytes||
       p->timer_ms||p->hidden!=(n==2)||!p->visibility_listener||
       !viewport_same(p->viewport,s->prior->viewport))return 0;
    guint changed=0;
    for(guint i=0;i<p->count;i++)
        changed+=!!memcmp(&s->prior->nodes[i],&p->nodes[i],sizeof(JNode));
    if(!apply_page(s->doc,s->prior,p,s->published,NULL,NULL))return 0;
    trial_metrics->commit_stage=13+n;
    if(g_strcmp0(s->doc->title,titles[n]))return 0;
    s->doc->script_hidden=!!p->hidden;
#ifdef LILT_PINNED_VIEW
    g_autofree guint8 *rgb=g_try_malloc(VIEW_BYTES);
    if(!rgb||!checked_surface(s->doc,surfaces[surface_order[n]],rgb)||!session_present(n,rgb))return 0;
#else
    if(!surface_matches(s->doc,surfaces[surface_order[n]]))return 0;
#endif
    trial_metrics->commit_stage=0;
    s->changed=MAX(changed,s->changed);
    memcpy(s->prior,p,bytes);
    s->received++;
    return 1;
}
static int session_next(OneSession *s,ScriptAction *a){
    if(!s->received||s->received!=s->sent+1||s->ended)return 0;
    if(s->sent==SESSION_ACTIONS){s->ended=1;return 0;}
    guint seq=s->sent+1;
    unsigned x=640,y=509;
#ifdef LILT_PINNED_VIEW
    if(!session_action(seq,&x,&y))return 0;
#endif
    *a=(ScriptAction){.document_id=s->id,.abi=SCRIPT_ABI,.sequence=seq,
                      .viewport=s->prior->viewport,.target=UINT32_MAX};
    if(seq==2||seq==3)a->event=seq==2?SCRIPT_HIDE:SCRIPT_SHOW;
    else{
        /* Use actual host hit testing + fixture-native checkbox state, not a
         * fabricated JS dispatch. Also prove a neighboring point is inert. */
        Node *target=field_at(s->doc,x,y);
        if(s->doc->script_hidden||!target||field_at(s->doc,600,509)||
           !live_control(s->doc,target)||native_control(target)!=SCRIPT_CHECK||
           field_disabled(target)||g_strcmp0(attr(target,"id"),"switch"))return 0;
        for(guint i=0;i<s->prior->count;i++)if(s->published[i]==target){a->target=i;break;}
        if(a->target>=s->prior->count||s->prior->nodes[a->target].field!=SCRIPT_CHECK)return 0;
        field_toggle(s->doc,target);
        a->event=field_checked(target)?SCRIPT_CHECK:SCRIPT_UNCHECK;
        if(a->event!=(seq==4?SCRIPT_UNCHECK:SCRIPT_CHECK))return 0;
    }
    s->sent++;
    return 1;
}
/* Only the measured initial DOM and five finite actions are transported.
 * Unrecognized input, unexpected output, or wrong order fails the session. */
int session_transfer(void *data,size_t bytes,int output){
    OneSession *s=current;
    if(!s||s->ended||!data)return -1;
    if(output)return session_accept(s,data,bytes)?0:-1;
    if(bytes!=sizeof(ScriptAction))return -1;
    return session_next(s,data)?0:-1;
}
static int run_session(Document *d,ScriptPage *p,Node **published,ProgramSet *set,ObserverResult *out){
    if(current||p->scripts!=2||p->hidden||p->capture_allowed||p->capture_all||
       p->local_inputs||p->local_inline||p->mse_allowed||p->progressive||
       !surface_matches(d,surfaces[0]))return 0;
    save_geometry(d,p);
    out->entry_nodes=p->count;out->marker=1;
    OneSession session={.doc=d,.prior=p,.published=published,.id=p->document_id};
    ScriptPage *result=NULL;
    current=&session;
    int status=run_realm(p,(const ProgramInfo *)set->info->data,set->text,&result);
    current=NULL;
    if(!status||result||!session.ended||session.sent!=SESSION_ACTIONS||
       session.received!=SESSION_ACTIONS+1||!session.changed||!out->attempted)return 0;
    out->marker=31;out->mutations=session.changed;
    return 1;
}
