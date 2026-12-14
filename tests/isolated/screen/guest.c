/* Controlled two-origin application. This is a new test role; neither the
 * public observer nor the pinned session acquires a visible output option.
 * Only the host-owned numeric slot can designate one synthetic data GET.
 * Two pipes; no network, decoder, desktop, file or device authority. */
#define _GNU_SOURCE
#ifdef LILT_TEST_NETWORK
#error the renderer translation unit must not link network services
#endif
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include "src/dom.c"
#include "src/scripts.c"
#include "src/classic_policy.h"
#include "src/fetch_wire.h"
#include "plan.h"
extern int screen_execute(const ScriptPage *,const ProgramInfo *,const char *);

typedef struct {
    Plan plan;
    Document *doc;
    ScriptPage *prior;
    Node *shown[NODES];
    guint8 *pixels;
    unsigned frames,step,delivered,asked,header,body,ended,turn_done,armed,can_get;
    TrialResult reply;
} Live;
static Live *current;

/* Give the private viewer opaque RGB only, never the unused fourth byte
 * or a Cairo surface handle. Require a matching readback acknowledgement. */
static int display_frame(Live *s,int repaint){
    if(s->frames>=MAX_FRAMES)return 0;
    if(repaint){
        cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,SW,SH);
        cairo_t *ctx=cairo_create(surface);
        render(s->doc,ctx,SW,SH);
        cairo_surface_flush(surface);
        const guint8 *data=cairo_image_surface_get_data(surface);
        int ok=!s->doc->truncated&&cairo_status(ctx)==CAIRO_STATUS_SUCCESS&&
            cairo_surface_status(surface)==CAIRO_STATUS_SUCCESS&&data&&
            cairo_image_surface_get_stride(surface)==SW*4;
        if(ok){
            const guint32 *row=(const guint32 *)data;
            for(unsigned i=0;i<SW*SH;i++){
                s->pixels[3*i]=(guint8)(row[i]>>16);
                s->pixels[3*i+1]=(guint8)(row[i]>>8);
                s->pixels[3*i+2]=(guint8)row[i];
            }
        }
        cairo_destroy(ctx);cairo_surface_destroy(surface);
        if(!ok)return 0;
    }
    Record frame=rec(s->plan.boot,FRAME,s->frames,SW,SH,SS,SN),ack;
    if(transfer(&frame,sizeof frame,1)||transfer(s->pixels,SN,1)||transfer(&ack,sizeof ack,0)||
       !match(ack,s->plan.boot,PAINTED,s->frames)||!geometry(ack))return 0;
    s->frames++;
    return 1;
}

static int accept_page(Live *s,const ScriptPage *p,size_t n){
    if(!s->turn_done||s->header||s->body||s->delivered!=s->step||
       n<SCRIPT_HEADER||n>sizeof *p||p->frame_bytes!=n||
       !wire_identify(p,s->step?FRAME_ACTION:FRAME_INITIAL,s->plan.boot.doc,s->step)||
       p->count!=s->prior->count||p->scripts!=1||p->faults||p->media_action||p->media_seek_us||
       p->audio.bytes||p->clip.bytes||p->prefix_bytes||p->audio_bytes||p->timer_ms||
       !p->visibility_listener||p->hidden!=(unsigned)!!s->doc->script_hidden||
       !viewport_same(p->viewport,s->prior->viewport))return 0;
    if(!apply_page(s->doc,s->prior,p,s->shown,NULL,NULL))return 0;
    memcpy(s->prior,p,n);
    s->delivered++;s->turn_done=s->armed=0;
    return display_frame(s,1);
}

/* The DOM event order is independent of the paint order: a tap on a
 * non-interactive pixel consumes a bounded paint, not a script event. */
static int input(Live *s,ScriptAction *a){
    if(!s->frames||s->delivered!=s->step+1||s->turn_done)return 0;
    for(;;){
        Record m;
        if(transfer(&m,sizeof m,0))return 0;
        if(match(m,s->plan.boot,END,s->frames)&&empty(m)){
            s->ended=1;return 0;
        }
        if(s->frames>=MAX_FRAMES||!valid_input(m,s->plan.boot,s->frames,s->doc->script_hidden))return 0;
        *a=(ScriptAction){.document_id=s->plan.boot.doc,.abi=SCRIPT_ABI,.sequence=s->step+1,
                          .viewport=s->prior->viewport,.target=UINT32_MAX};
        if(m.a==TAP){
            Node *field=field_at(s->doc,m.b,m.c);
            if(!field){
                if(!display_frame(s,0))return 0;
                continue;
            }
            if(!live_control(s->doc,field)||field_disabled(field)||native_control(field)!=SCRIPT_CHECK)return 0;
            for(unsigned i=0;i<s->prior->count;i++)if(s->shown[i]==field){a->target=i;break;}
            if(a->target>=s->prior->count||s->prior->nodes[a->target].field!=SCRIPT_CHECK)return 0;
            field_toggle(s->doc,field);
            a->event=field_checked(field)?SCRIPT_CHECK:SCRIPT_UNCHECK;
            s->armed=1;
        }else{
            s->doc->script_hidden=m.a==HIDE;
            a->event=s->doc->script_hidden?SCRIPT_HIDE:SCRIPT_SHOW;
        }
        s->step++;
        return 1;
    }
}

static int query(Live *s,const TrialQuery *q){
    if(s->turn_done||s->delivered!=s->step||q->abi!=SCRIPT_ABI||
       q->document_id!=s->plan.boot.doc||q->step!=s->step||q->id!=s->asked+1||
       q->first||q->last||*q->integrity)return 0;
    if(q->kind==TRIAL_END){
        if(q->cors||*q->target)return 0;
        s->turn_done=1;return 1;
    }
    if(q->kind!=TRIAL_GET||q->cors!=1||!s->armed||s->doc->script_hidden||s->asked||
       !memchr(q->target,0,sizeof q->target)||strcmp(q->target,s->plan.resource))return 0;
    s->asked++;
    Record request=rec(s->plan.boot,FETCH,s->frames,QUERY_SLOT,s->asked,s->step,0),reply;
    if(transfer(&request,sizeof request,1)||transfer(&reply,sizeof reply,0)||
       !match(reply,s->plan.boot,RESPONSE,s->frames)||reply.a!=QUERY_SLOT||reply.b!=s->asked||
       (reply.c!=0&&reply.c!=200)||reply.d>DATA_MAX||(reply.c==0)!=(reply.d==0))return 0;
    s->reply=(TrialResult){.kind=q->kind,.id=q->id,.abi=SCRIPT_ABI,.step=s->step,
                           .document_id=q->document_id,.status=reply.c,.bytes=reply.d};
    if(reply.c){
        if(!s->can_get||transfer(s->reply.data,reply.d,0)||!approved_data(s->reply.data,reply.d))return 0;
        s->reply.cors=1;
        g_strlcpy(s->reply.url,s->plan.resource,sizeof s->reply.url);
        g_strlcpy(s->reply.mime,"application/json",sizeof s->reply.mime);
    }
    s->header=1;
    return 1;
}

/* All script-visible replies and input are constructed here. Never copy
 * guest URLs, integrity strings, DOM nodes or JS messages to the broker. */
int screen_exchange(void *data,size_t bytes,int output){
    Live *s=current;
    if(!s||!data||s->ended)return -1;
    if(s->header){
        if(output||bytes!=offsetof(TrialResult,data))return -1;
        memcpy(data,&s->reply,bytes);
        s->header=0;s->body=s->reply.bytes;return 0;
    }
    if(s->body){
        if(output||bytes!=s->body)return -1;
        memcpy(data,s->reply.data,bytes);s->body=0;return 0;
    }
    if(output&&bytes==sizeof(TrialQuery))return query(s,data)?0:-1;
    if(output)return accept_page(s,data,bytes)?0:-1;
    return bytes==sizeof(ScriptAction)&&input(s,data)?0:-1;
}

static int start(Live *s,Response *page,Response *asset){
    (void)inline_source;
    Document *d=s->doc;
    if(!classic_document(d,page)||!origin_allows(&d->origin,asset->url)||
       !policy_url(d,CSP_SCRIPT_ELEM,asset->url)||d->capture_allowed||d->capture_all)return 0;
    s->can_get=policy_url(d,CSP_CONNECT,s->plan.resource);
    if(s->can_get!=(s->plan.boot.c==SHARE_YES))return 0;
    unsigned scripts=0;
    for(unsigned i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!tag(n,"script"))continue;
        if(++scripts!=1||template_content(n)||strcmp(attr(n,"src"),"/actions.js")||
           !field_has(n,"integrity")||!field_has(n,"defer")||
           !classic_source(d,n,asset,SCRIPT_MAX_BYTES+1))return 0;
    }
    if(scripts!=1)return 0;
    d->viewport_w=SW;d->viewport_h=SH;
    /* One new worker per document. Retain the authenticated TLS tuple;
     * the session owner, not a page field, chooses its opaque wire id. */
    d->origin.document_id=s->plan.boot.doc;
    g_autoptr(GArray) scripts_info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=scripts_info};
    ScriptPage *p=s->prior;
    if(!collect_page(d,p,&set)||p->scripts!=1||!wire_seal(p,FRAME_DOCUMENT,0))return 0;
    for(unsigned i=0;i<p->count;i++)s->shown[i]=g_ptr_array_index(d->nodes,p->nodes[i].index);
    save_geometry(d,p);
    current=s;
    int ok=screen_execute(p,(const ProgramInfo *)scripts_info->data,set.text[0]);
    current=NULL;
    return ok&&s->ended&&s->delivered==s->step+1&&!s->header&&!s->body&&!s->turn_done;
}

static int application(const Plan *plan){
    Record packet;
    guint8 html[PAGE_MAX],script[SCRIPT_MAX_BYTES];
    char policy[POLICY_MAX];
    if(transfer(&packet,sizeof packet,0)||!match(packet,plan->boot,MANIFEST,0)||
       packet.a>sizeof html||packet.b>sizeof script||packet.c!=strlen(plan->policy)||packet.d!=2||
       transfer(html,packet.a,0)||transfer(script,packet.b,0)||transfer(policy,packet.c,0)||
       !approved_body(plan,html,packet.a)||!approved_source(script,packet.b)||
       memcmp(policy,plan->policy,packet.c))return 4;
    policy[packet.c]=0;
    g_autoptr(GBytes) body=g_bytes_new_static(html,packet.a);
    g_autoptr(GBytes) src=g_bytes_new_static(script,packet.b);
    g_autofree Live *s=g_new0(Live,1);
    s->plan=*plan;
    Response page={.url=s->plan.article,.mime="text/html",.csp=policy,.body=body,.status=200};
    Response js={.url=s->plan.asset,.mime="text/javascript",.body=src,.status=200};
    s->doc=parse_mode(page.url,(const char *)html,packet.a,FALSE,page.csp,FALSE,NULL,NULL);
    if(!s->doc)return 5;
    s->prior=g_new0(ScriptPage,1);
    s->pixels=g_malloc(SN);
    int ok=start(s,&page,&js);
    free_document(s->doc);g_free(s->pixels);g_free(s->prior);
    if(!ok)return 6;
    Record done=rec(plan->boot,DONE,s->frames,s->step,s->asked,s->delivered,0);
    char extra;
    return read(0,&extra,1)==0&&!transfer(&done,sizeof done,1)?0:7;
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 9;
    uint32_t ready[]={OBS_READY,SCR_VERSION,MAX_FRAMES,SN};
    Record init;Plan plan;
    if(transfer(ready,sizeof ready,1)||transfer(&init,sizeof init,0)||!make_plan(&plan,init))return 3;
    return application(&plan);
}
