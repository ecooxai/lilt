/* Private TLS transaction service, never linked to the UI or the renderer.
 * No command line, resolver, arbitrary target, proxy, cookie or client cert.
 * One fixture-owned CA trust anchor and a finite set of predeclared GET slots. */
#define _GNU_SOURCE
#include "src/net.c"
#include "src/classic_policy.h"
#include "plan.h"
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <fcntl.h>
#include <sys/resource.h>

/* No home page in this executable. Only the exact HTTPS plan is used. */
const char *start_page="";

static int io(void *bytes,size_t n,int output){
    guint8 *p=bytes;
    while(n){
        ssize_t r=output?write(1,p,n):read(0,p,n);
        if(r<0&&errno==EINTR)continue;
        if(r<=0)return 0;
        p+=r;n-=(size_t)r;
    }
    return 1;
}
typedef struct {
    const char *origin,*mime,*etag;
    guint receipts;
    int valid;
    SoupMessage *bound;
} Check;

static void headers(SoupMessage *msg,gpointer pointer){
    Check *check=pointer;
    SoupMessageHeaders *h=soup_message_get_response_headers(msg);
    const char *cors=soup_message_headers_get_list(h,"Access-Control-Allow-Origin");
    const char *type=soup_message_headers_get_list(h,"Content-Type");
    check->receipts++;
    check->valid=soup_message_get_status(msg)==200&&!g_strcmp0(check->origin,cors)&&
        !g_strcmp0(type,check->mime)&&
        (!check->etag||!g_strcmp0(check->etag,soup_message_headers_get_list(h,"ETag")))&&!soup_message_headers_get_one(h,"Content-Encoding")&&
        !soup_message_headers_get_one(h,"Set-Cookie")&&!soup_message_headers_get_one(h,"Refresh")&&
        soup_message_get_tls_peer_certificate(msg)&&!soup_message_get_tls_peer_certificate_errors(msg);
}
static void queued(SoupSession *s,SoupMessage *msg,gpointer check){
    (void)s;
    Check *h=check;
    if(h->bound){h->receipts++;return;}
    h->bound=g_object_ref(msg);
    g_signal_connect(msg,"got-headers",G_CALLBACK(headers),check);
}
typedef struct {
    SoupSession *session;
    GCancellable *cancel;
    guint role,slots;
    gsize left;
    gint64 until;
} Lane;

static Response *read_one(Lane *lane,const char *url,const char *owner,const char *origin,
                          const char *mime,gsize max){
    gint64 wait=MIN(650*G_TIME_SPAN_MILLISECOND,lane->until-g_get_monotonic_time());
    if(wait<=0||!lane->slots||!lane->left)return NULL;
    lane->slots--;
    Check check={.origin=origin,.mime=mime,.etag=!strcmp(mime,"video/mp4")?(lane->role==STREAM?STREAM_TAG:FILM_TAG):NULL};
    gulong handler=g_signal_connect(lane->session,"request-queued",G_CALLBACK(queued),&check);
    ResourceBudget budget;
    budget_start(&budget,lane->cancel,wait,lane->left,1);
    Response *r=request_with_origin(url,owner,MIN(max,lane->left),lane->session,NULL,NULL,origin,&budget);
    int ok=budget_finish(&budget);
    g_signal_handler_disconnect(lane->session,handler);
    if(check.bound){
        g_signal_handlers_disconnect_by_data(check.bound,&check);
        g_clear_object(&check.bound);
    }
    lane->left=budget.left;
    if(!ok||check.receipts!=1||!check.valid||!r||r->status!=200||
       g_strcmp0(url,r->url)||g_strcmp0(mime,r->mime)||r->refresh){
        free_response(r);return NULL;
    }
    return r;
}
static int article(Lane *lane,const Plan *p){
    Response *page=read_one(lane,p->article,NULL,NULL,"text/html",PAGE_MAX),*js=NULL,*model=NULL;
    guint8 combined[SCRIPT_MAX_BYTES];
    if(!page)return 0;
    int ok=0;
    gsize n=0,len=0;
    const guint8 *html=g_bytes_get_data(page->body,&n);
    if(!approved_body(p,html,n)||g_strcmp0(page->csp,p->policy)||!classic_policy(page->csp))goto done;
    /* A pinned script-src 'self' and integrity-bearing script element are
     * both in the checked bytes. A failed page can never trigger script IO. */
    js=read_one(lane,p->asset,p->site,NULL,"text/javascript",SCRIPT_MAX_BYTES);
    if(!js||js->csp)goto done;
    const guint8 *program=g_bytes_get_data(js->body,&len);
    if(is_catalog(p->boot.c)){
        if(len!=CATALOG_VIEW_SIZE||len>=sizeof combined||!pinned(program,len,CATALOG_VIEW_SHA))goto done;
        model=read_one(lane,p->second,p->site,NULL,"text/javascript",sizeof combined-len);
        if(!model||model->csp)goto done;
        gsize extra=0;
        const guint8 *next=g_bytes_get_data(model->body,&extra);
        if(!extra||extra>sizeof combined-len)goto done;
        memcpy(combined,program,len);memcpy(combined+len,next,extra);
        len+=extra;program=combined;
    }
    if(!approved_source(p,program,len))goto done;
    Record body=rec(p->boot,MANIFEST,0,(unsigned)n,(unsigned)len,(unsigned)strlen(page->csp),manifest_count(p->boot.c));
    ok=io(&body,sizeof body,1)&&io((void *)html,n,1)&&io((void *)program,len,1)&&
       io(page->csp,body.c,1);
done:
    free_response(model);free_response(js);free_response(page);return ok;
}
static int data(Lane *lane,const Plan *p,Record query){
    Record reply=rec(p->boot,RESPONSE,query.seq,query.a,query.b,0,0);
    /* The trusted plan's exact policy was compared against the TLS headers.
     * Never dispatch a third request if connect-src did not name the peer. */
    Response *r=p->boot.c==SHARE_YES?read_one(lane,p->resource,p->peer,p->site,"application/json",DATA_MAX):NULL;
    gsize n=0;
    const guint8 *bytes=r?g_bytes_get_data(r->body,&n):NULL;
    if(bytes&&!r->csp&&approved_data(bytes,n)){
        reply.c=200;reply.d=(unsigned)n;
    }
    int ok=io(&reply,sizeof reply,1)&&(!reply.d||io((void *)bytes,reply.d,1));
    free_response(r);
    return ok;
}
/* During an outstanding media request a second request is not permitted.
 * The private controller cancels by closing its write end. A dedicated
 * poll watcher interrupts synchronous TLS I/O without waiting for GTK, a
 * server response or the normal 650-ms deadline. */
typedef struct {int stop; GCancellable *cancel;} StopWatch;
static gpointer monitor_close(gpointer pointer){
    StopWatch *w=pointer;
    struct pollfd io[]={{0,POLLIN,0},{w->stop,POLLIN,0}};
    int status;
    do status=poll(io,2,700);while(status<0&&errno==EINTR);
    if(status<=0||io[0].revents||!(io[1].revents&POLLHUP))g_cancellable_cancel(w->cancel);
    return NULL;
}
static int preload(Lane *lane,const Plan *p){
    g_autoptr(GChecksum) actual=g_checksum_new(G_CHECKSUM_SHA256);
    if(!actual)return 7;
    for(unsigned i=0;i<FILM_PARTS;i++){
        unsigned step=lane->role==STREAM&&i>=STREAM_HEAD?2:0;
        if(step&&i==STREAM_HEAD){
            /* Do not acquire the tail before a host-delivered gesture and
             * a successful readback of the actual first decoded frame. */
            Record event,ack;
            if(!io(&event,sizeof event,0)||!valid_input(event,p->boot,1,0)||event.a!=TAP||
               event.b<160||event.b>=160+FILM_WIDTH||event.c<141||event.c>=141+FILM_HEIGHT||
               !io(&ack,sizeof ack,0)||!match(ack,p->boot,PAINTED,1)||!geometry(ack))return 6;
        }
        Record query;
        if(!io(&query,sizeof query,0)||!match(query,p->boot,FETCH,step)||
           query.a!=MOVIE_SLOT||query.b!=i+1||query.c!=step||query.d)return 6;
        char url[128];
        g_snprintf(url,sizeof url,"%s%u",p->resource,i);
        int notify[2];
        if(pipe2(notify,O_CLOEXEC))return 7;
        StopWatch watch={notify[0],lane->cancel};
        GThread *thread=g_thread_try_new("lilt-cancel",monitor_close,&watch,NULL);
        if(!thread){close(notify[0]);close(notify[1]);return 7;}
        Response *r=read_one(lane,url,p->peer,p->site,"video/mp4",part_size(lane->role,i));
        close(notify[1]);g_thread_join(thread);close(notify[0]);
        if(g_cancellable_is_cancelled(lane->cancel)){free_response(r);return 9;}
        gsize n=0;
        const guint8 *bytes=r?g_bytes_get_data(r->body,&n):NULL;
        int valid=bytes&&!r->csp&&pinned_part(lane->role,i,bytes,n);
        if(valid){
            g_checksum_update(actual,bytes,n);
            if(i+1==FILM_PARTS)valid=!strcmp(g_checksum_get_string(actual),lane->role==STREAM?STREAM_HASH:FILM_HASH);
        }
        Record reply=rec(p->boot,RESPONSE,step,MOVIE_SLOT,i+1,valid?200:0,valid?(unsigned)n:0);
        int ok=io(&reply,sizeof reply,1)&&(!valid||io((void *)bytes,n,1));
        free_response(r);
        if(!ok)return 7;
        if(!valid)break;
    }
    char extra;
    return read(0,&extra,1)==0?0:8;
}

int main(int argc,char **argv){
    (void)argv;
    (void)classic_document;(void)inline_source;(void)classic_source;
    alarm(7);
    const struct rlimit core={0,0},cpu={2,2},mem={512*1024*1024,512*1024*1024};
    if(argc!=1||setrlimit(RLIMIT_CORE,&core)||setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem))return 2;
    Record boot,consent,request;
    Plan p;
    if(!io(&boot,sizeof boot,0)||!make_plan(&p,boot))return 3;
    g_autofree char *ca=g_canonicalize_filename("root.pem",NULL);
    g_autoptr(GTlsDatabase) db=g_tls_file_database_new(ca,NULL);
    if(!db)return 4;
    g_autoptr(SoupSession) session=soup_session_new_with_options("timeout",1u,"user-agent",ua_default(),NULL);
    soup_session_set_proxy_resolver(session,NULL);
    soup_session_set_tls_database(session,db);
    soup_session_remove_feature_by_type(session,SOUP_TYPE_CONTENT_DECODER);
    g_autoptr(GCancellable) cancel=g_cancellable_new();
    int movie=is_movie(boot.c);
    Lane lane={session,cancel,boot.c,2+(movie?FILM_PARTS:1),
               PAGE_MAX+SCRIPT_MAX_BYTES+(movie?total_bytes(boot.c):DATA_MAX),g_get_monotonic_time()+4800000};
    if(!article(&lane,&p))return 5;
    if(is_catalog(boot.c)){
        char more;
        return lane.slots==0&&read(0,&more,1)==0?0:8;
    }
    if(movie)return preload(&lane,&p);
    /* Only the trusted host can provide this event. Never accept a URI
     * from a renderer, and use no part of the event as a destination. */
    if(!io(&consent,sizeof consent,0)||!valid_input(consent,boot,consent.seq,0)||consent.a!=TAP||
       !io(&request,sizeof request,0)||!gate_query(request,boot,consent.seq))return 6;
    if(!data(&lane,&p,request))return 7;
    char byte;
    return read(0,&byte,1)==0?0:8;
}
