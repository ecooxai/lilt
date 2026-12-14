/* Controlled two-origin application. This is a new test role; neither the
 * public observer nor the pinned session acquires a visible output option.
 * Only host-owned numbered slots can designate pinned private GETs.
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
extern int screen_execute(const ScriptPage *,const ProgramInfo *,const char *const *);

typedef struct {
    Plan plan;
    Document *doc;
    ScriptPage *prior,*pending;
    guint8 *movie;
    unsigned movie_target,started,finished;
    Node *shown[NODES],*focused;
    unsigned transition;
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
        if(s->focused){
            /* The production editor is a GTK widget. This disconnected
             * frame instead draws the caret over its own field pixels. */
            const Node *f=s->focused;
            if(f->x<2||f->y<2||f->x+f->w+2>SW||f->y+f->h+2>SH){
                cairo_destroy(ctx);cairo_surface_destroy(surface);return 0;
            }
            size_t n=strlen(field_value(f));
            cairo_save(ctx);
            cairo_set_source_rgb(ctx,.53,.94,.82);
            cairo_set_line_width(ctx,2);
            double x=f->x,y=f->y,w=f->w,h=f->h;
            cairo_arc(ctx,x+w-10,y+10,12,-G_PI/2,0);
            cairo_arc(ctx,x+w-10,y+h-10,12,0,G_PI/2);
            cairo_arc(ctx,x+10,y+h-10,12,G_PI/2,G_PI);
            cairo_arc(ctx,x+10,y+10,12,G_PI,1.5*G_PI);
            cairo_close_path(ctx);
            cairo_stroke(ctx);
            cairo_set_source_rgb(ctx,.03,.20,.33);
            cairo_rectangle(ctx,f->x+16+18*n,f->y+14,2,26);cairo_fill(ctx);
            cairo_restore(ctx);
        }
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
        if(s->movie){
            Node *v=s->doc->buffered_video;
            if(!v||v->x!=160||v->y!=141||v->w!=FILM_WIDTH||v->h!=FILM_HEIGHT)return 0;
            for(unsigned y=0;y<FILM_HEIGHT;y++)
                memcpy(s->pixels+(141+y)*SS+160*3,s->movie+y*FILM_WIDTH*3,FILM_WIDTH*3);
        }
    }
    Record frame=rec(s->plan.boot,FRAME,s->frames,SW,SH,SS,SN),ack;
    if(transfer(&frame,sizeof frame,1)||transfer(s->pixels,SN,1)||transfer(&ack,sizeof ack,0)||
       !match(ack,s->plan.boot,PAINTED,s->frames)||!geometry(ack))return 0;
    s->frames++;
    return 1;
}

static int accept_page(Live *s,const ScriptPage *p,size_t n,GBytes *movie){
    if(!s->turn_done||s->header||s->body||s->delivered!=s->step||
       n<SCRIPT_HEADER||n>sizeof *p||p->frame_bytes!=n||
       !wire_identify(p,s->step?FRAME_ACTION:FRAME_INITIAL,s->plan.boot.doc,s->step)||
       p->count!=s->prior->count||p->scripts!=s->prior->scripts||p->faults||p->media_action||p->media_seek_us||
       p->audio.bytes||!!p->clip.bytes!=!!movie||p->audio_bytes||p->timer_ms||
       (!p->visibility_listener&&!is_movie(s->plan.boot.c)&&!is_catalog(s->plan.boot.c))||p->hidden!=(unsigned)!!s->doc->script_hidden||
       !viewport_same(p->viewport,s->prior->viewport))return 0;
    if(!apply_page(s->doc,s->prior,p,s->shown,movie,NULL))return 0;
    if(movie&&s->plan.boot.c==STREAM){
        LiltFeed *feed=s->doc->feed;
        if(!feed||feed->failed||feed->audio||feed->size!=p->clip.bytes||
           !!feed->finished==!!p->prefix_bytes)return 0;
        if(feed->finished){
            gsize length=0;
            const void *bytes=g_bytes_get_data(s->doc->buffered_clip,&length);
            if(length!=STREAM_BYTES||!clip_pin(STREAM,bytes,length))return 0;
            Record sealed=rec(s->plan.boot,STREAM_FULL,s->frames,STREAM_BYTES,STREAM_PREFIX,FILM_PARTS,0);
            if(transfer(&sealed,sizeof sealed,1)||transfer((void *)bytes,length,1))return 0;
        }
    }
    memcpy(s->prior,p,n);
    s->delivered++;s->turn_done=s->armed=0;
    return display_frame(s,1);
}

/* Only a hit-tested native video control can hand a sealed, recognisable
 * SourceBuffer to the broker. No file name, IDL string or guest URL crosses.
 * Decoder ticks are accepted one at a time after the matching native paint. */
static int begin_movie(Live *s,Record m){
    Node *v=s->doc->buffered_video;
    int early=s->plan.boot.c==STREAM;
    if(!v||s->started||s->frames!=1||
       !valid_input(m,s->plan.boot,1,0)||m.a!=TAP||field_at(s->doc,m.b,m.c)!=v||
       field_kind(v)!=FIELD_VIDEO||field_disabled(v)||!field_has(v,"controls"))return 0;
    unsigned target=0;
    while(target<s->prior->count&&s->shown[target]!=v)target++;
    if(target==s->prior->count)return 0;
    gsize n=0;
    const void *src=NULL;
    if(early){
        LiltFeed *feed=s->doc->feed;
        if(!feed||feed->finished||feed->failed||feed->audio||feed->size!=STREAM_PREFIX||
           s->doc->buffered_clip||s->asked!=STREAM_HEAD)return 0;
        src=lilt_mse_prefix(feed->gate,&n);
    }else{
        if(!s->doc->buffered_clip)return 0;
        src=g_bytes_get_data(s->doc->buffered_clip,&n);
    }
    if(!src||n!=(early?STREAM_PREFIX:FILM_BYTES)||!clip_pin(s->plan.boot.c,src,n))return 0;
    Record start=rec(s->plan.boot,MOVIE_OPEN,1,(unsigned)n,FILM_WIDTH,FILM_HEIGHT,FILM_FRAMES);
    if(transfer(&start,sizeof start,1)||transfer((void *)src,n,1))return 0;
    s->started=1;s->movie_target=target;
    return 1;
}

static int movie_action(Live *s,Record m,ScriptAction *a){
    if(!s->started||s->finished||s->step>=FILM_SAMPLES+1||
       s->frames!=s->step+1||s->movie_target>=s->prior->count||
       s->shown[s->movie_target]!=s->doc->buffered_video)return 0;
    int end=s->step==FILM_SAMPLES;
    if(!match(m,s->plan.boot,end?MOVIE_END:MOVIE_SAMPLE,s->frames)||
       m.a!=s->step*FILM_STEP||m.b!=m.a*1000000u/FILM_FRAMES||
       m.c!=FILM_WIDTH||m.d!=FILM_HEIGHT)return 0;
    if(!end){
        if(!s->movie)s->movie=g_malloc(FILM_RGB);
        if(transfer(s->movie,FILM_RGB,0))return 0;
    }
    int stream=s->plan.boot.c==STREAM;
    int early=stream&&!s->doc->buffered_clip;
    if(early&&s->step>=2)return 0;
    *a=(ScriptAction){.abi=SCRIPT_ABI,.document_id=s->plan.boot.doc,
        .target=s->movie_target,.viewport=s->prior->viewport,.sequence=s->step+1,
        .event=SCRIPT_PLAYBACK,.playback={.pts_us=m.b,.duration_us=early?-1:1000000,.buffered_us=early?m.b:1000000,
        .width=FILM_WIDTH,.height=FILM_HEIGHT,
        .flags=PLAY_FRAME|PLAY_MUTED|(stream?PLAY_PROGRESSIVE:0)|(end?PLAY_ENDED|PLAY_PAUSED:0)}};
    s->step++;s->finished=end;
    return 1;
}

#include "catalog_input.h"

/* The DOM event order is independent of the paint order: a tap on a
 * non-interactive pixel consumes a bounded paint, not a script event. */
static int input(Live *s,ScriptAction *a){
    if(!s->frames||s->delivered!=s->step+1||s->turn_done)return 0;
    for(;;){
        Record m;
        if(transfer(&m,sizeof m,0))return 0;
        if(match(m,s->plan.boot,END,s->frames)&&empty(m)){
            if((s->started&&!s->finished)||(is_catalog(s->plan.boot.c)&&!s->transition))return 0;
            s->ended=1;return 0;
        }
        if(is_catalog(s->plan.boot.c)){
            if(!catalog_action(s,m))return 0;
            continue;
        }
        if(is_movie(s->plan.boot.c)){
            if(!s->started&&(!begin_movie(s,m)||transfer(&m,sizeof m,0)))return 0;
            return movie_action(s,m,a);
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
    if(is_catalog(s->plan.boot.c))return 0;
    if(is_movie(s->plan.boot.c)){
        unsigned step=s->plan.boot.c==STREAM&&s->asked>=STREAM_HEAD?2:0;
        if(s->step!=step||s->frames!=step||(step&&!s->started)||!s->can_get||s->asked>=FILM_PARTS||
           q->kind!=TRIAL_GET||q->cors!=1||!memchr(q->target,0,sizeof q->target))return 0;
        char target[128];
        g_snprintf(target,sizeof target,"%s%u",s->plan.resource,s->asked);
        if(strcmp(target,q->target))return 0;
        unsigned i=s->asked++;
        Record request=rec(s->plan.boot,FETCH,step,MOVIE_SLOT,s->asked,step,0),reply;
        if(transfer(&request,sizeof request,1)||transfer(&reply,sizeof reply,0)||
           !match(reply,s->plan.boot,RESPONSE,step)||reply.a!=MOVIE_SLOT||reply.b!=s->asked||
           (reply.c!=0&&reply.c!=200)||reply.d>FILM_LIMIT||reply.d>sizeof s->reply.data||
           reply.d!=(reply.c?part_size(s->plan.boot.c,i):0))return 0;
        s->reply=(TrialResult){.kind=q->kind,.id=q->id,.abi=SCRIPT_ABI,.step=step,
                               .document_id=q->document_id,.status=reply.c,.bytes=reply.d};
        if(reply.c){
            if(transfer(s->reply.data,reply.d,0)||!pinned_part(s->plan.boot.c,i,s->reply.data,reply.d))return 0;
            s->reply.cors=1;
            g_strlcpy(s->reply.url,target,sizeof s->reply.url);
            g_strlcpy(s->reply.mime,"video/mp4",sizeof s->reply.mime);
        }
        s->header=1;return 1;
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
    if(s->pending){
        if(!output||bytes!=s->pending->clip.bytes||!clip_pin(s->plan.boot.c,data,bytes))return -1;
        g_autoptr(GBytes) clip=g_bytes_new(data,bytes);
        g_autofree ScriptPage *frame=g_steal_pointer(&s->pending);
        return accept_page(s,frame,frame->frame_bytes,clip)?0:-1;
    }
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
    if(output){
        const ScriptPage *f=data;
        if(bytes<SCRIPT_HEADER||bytes>sizeof *f||bytes!=f->frame_bytes)return -1;
        if(!f->clip.bytes)return accept_page(s,f,bytes,NULL)?0:-1;
        unsigned role=s->plan.boot.c;
        int early=role==STREAM&&s->step==0;
        unsigned part_count=early?STREAM_HEAD:FILM_PARTS;
        unsigned total=early?STREAM_PREFIX:total_bytes(role);
        if(!is_movie(role)||s->step!=((role==STREAM&&!early)?2u:0u)||
           s->asked!=part_count||!s->turn_done||
           !wire_identify(f,s->step?FRAME_ACTION:FRAME_INITIAL,s->plan.boot.doc,s->step)||
           !f->mse_allowed||f->clip.bytes!=total||f->clip.count!=part_count||f->clip.node>=f->count||
           !memchr(f->clip.mime,0,sizeof f->clip.mime)||
           strcmp(f->clip.mime,role==STREAM?STREAM_TYPE:FILM_TYPE)||
           f->prefix_bytes!=(early?total:0)||f->prefix_offset||
           f->audio.bytes||f->audio_bytes||f->audio_offset)return -1;
        for(unsigned i=0;i<part_count;i++)if(f->clip.pieces[i]!=part_size(role,i))return -1;
        s->pending=g_memdup2(f,bytes);
        return 0;
    }
    return bytes==sizeof(ScriptAction)&&input(s,data)?0:-1;
}

static int start(Live *s,Response *page,Response *asset,Response *model){
    (void)inline_source;
    Document *d=s->doc;
    if(!classic_document(d,page)||!origin_allows(&d->origin,asset->url)||
       !policy_url(d,CSP_SCRIPT_ELEM,asset->url)||d->capture_allowed||d->capture_all)return 0;
    s->can_get=policy_url(d,CSP_CONNECT,s->plan.resource);
    int film=is_movie(s->plan.boot.c);
    int browse=is_catalog(s->plan.boot.c);
    if(s->can_get!=(s->plan.boot.c!=SHARE_NO&&!browse)||(film&&!policy_url(d,CSP_MEDIA,"blob:")))return 0;
    if(browse&&(!model||!origin_allows(&d->origin,model->url)||
       !policy_url(d,CSP_SCRIPT_ELEM,model->url)))return 0;
    unsigned scripts=0,needed=browse?2:1;
    for(unsigned i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!tag(n,"script"))continue;
        const char *expected=browse?(scripts?"/model.js":"/view.js"):film?"/film.js":"/actions.js";
        if(scripts>=needed||template_content(n)||strcmp(attr(n,"src"),expected)||
           !field_has(n,"integrity")||!!field_has(n,"defer")!=(!scripts)||
           !classic_source(d,n,scripts?model:asset,SCRIPT_MAX_BYTES+1))return 0;
        scripts++;
    }
    if(scripts!=needed)return 0;
    d->viewport_w=SW;d->viewport_h=SH;
    /* One new worker per document. Retain the authenticated TLS tuple;
     * the session owner, not a page field, chooses its opaque wire id. */
    d->origin.document_id=s->plan.boot.doc;
    g_autoptr(GArray) scripts_info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=scripts_info};
    ScriptPage *p=s->prior;
    if(!collect_page(d,p,&set)||p->scripts!=needed)return 0;
    p->mse_allowed=film;
    p->progressive=s->plan.boot.c==STREAM;
    if(!wire_seal(p,FRAME_DOCUMENT,0))return 0;
    for(unsigned i=0;i<p->count;i++)s->shown[i]=g_ptr_array_index(d->nodes,p->nodes[i].index);
    save_geometry(d,p);
    current=s;
    int ok=screen_execute(p,(const ProgramInfo *)scripts_info->data,set.text);
    current=NULL;
    return ok&&s->ended&&s->delivered==s->step+1&&!s->header&&!s->body&&!s->turn_done;
}

static int application(const Plan *plan){
    Record packet;
    guint8 html[PAGE_MAX],script[SCRIPT_MAX_BYTES];
    char policy[POLICY_MAX];
    if(transfer(&packet,sizeof packet,0)||!match(packet,plan->boot,MANIFEST,0)||
       packet.a>sizeof html||packet.b>sizeof script||packet.c!=strlen(plan->policy)||packet.d!=manifest_count(plan->boot.c)||
       transfer(html,packet.a,0)||transfer(script,packet.b,0)||transfer(policy,packet.c,0)||
       !approved_body(plan,html,packet.a)||!approved_source(plan,script,packet.b)||
       memcmp(policy,plan->policy,packet.c))return 4;
    policy[packet.c]=0;
    g_autoptr(GBytes) body=g_bytes_new_static(html,packet.a);
    int browse=is_catalog(plan->boot.c);
    g_autoptr(GBytes) src=g_bytes_new_static(script,browse?CATALOG_VIEW_SIZE:packet.b);
    g_autoptr(GBytes) second=browse?g_bytes_new_static(script+CATALOG_VIEW_SIZE,CATALOG_MODEL_SIZE):NULL;
    g_autofree Live *s=g_new0(Live,1);
    s->plan=*plan;
    Response page={.url=s->plan.article,.mime="text/html",.csp=policy,.body=body,.status=200};
    Response js={.url=s->plan.asset,.mime="text/javascript",.body=src,.status=200};
    s->doc=parse_mode(page.url,(const char *)html,packet.a,FALSE,page.csp,FALSE,NULL,NULL);
    if(!s->doc)return 5;
    s->prior=g_new0(ScriptPage,1);
    s->pixels=g_malloc(SN);
    Response model={.url=s->plan.second,.mime="text/javascript",.body=second,.status=200};
    int ok=start(s,&page,&js,browse?&model:NULL);
    g_free(s->pending);g_free(s->movie);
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
