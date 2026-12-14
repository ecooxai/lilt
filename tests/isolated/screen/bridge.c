/* Private TLS transaction service, never linked to the UI or the renderer.
 * No command line, resolver, arbitrary target, proxy, cookie or client cert.
 * One fixture-owned CA trust anchor and three predeclared GET slots. */
#define _GNU_SOURCE
#include "src/net.c"
#include "src/classic_policy.h"
#include "plan.h"
#include <unistd.h>
#include <errno.h>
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
    const char *origin,*mime;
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
        !g_strcmp0(type,check->mime)&&!soup_message_headers_get_one(h,"Content-Encoding")&&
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
    guint slots;
    gsize left;
    gint64 until;
} Lane;

static Response *read_one(Lane *lane,const char *url,const char *owner,const char *origin,
                          const char *mime,gsize max){
    gint64 wait=MIN(650*G_TIME_SPAN_MILLISECOND,lane->until-g_get_monotonic_time());
    if(wait<=0||!lane->slots||!lane->left)return NULL;
    lane->slots--;
    Check check={.origin=origin,.mime=mime};
    gulong handler=g_signal_connect(lane->session,"request-queued",G_CALLBACK(queued),&check);
    ResourceBudget budget;
    budget_start(&budget,NULL,wait,lane->left,1);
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
    Response *page=read_one(lane,p->article,NULL,NULL,"text/html",PAGE_MAX),*js=NULL;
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
    if(!approved_source(program,len))goto done;
    Record body=rec(p->boot,MANIFEST,0,(unsigned)n,(unsigned)len,(unsigned)strlen(page->csp),2);
    ok=io(&body,sizeof body,1)&&io((void *)html,n,1)&&io((void *)program,len,1)&&
       io(page->csp,body.c,1);
done:
    free_response(js);free_response(page);return ok;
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
    Lane lane={session,3,PAGE_MAX+SCRIPT_MAX_BYTES+DATA_MAX,g_get_monotonic_time()+4800000};
    if(!article(&lane,&p))return 5;
    /* Only the trusted host can provide this event. Never accept a URI
     * from a renderer, and use no part of the event as a destination. */
    if(!io(&consent,sizeof consent,0)||!valid_input(consent,boot,consent.seq,0)||consent.a!=TAP||
       !io(&request,sizeof request,0)||!gate_query(request,boot,consent.seq))return 6;
    if(!data(&lane,&p,request))return 7;
    char byte;
    return read(0,&byte,1)==0?0:8;
}
