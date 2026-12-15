/* One private TLS document. No host/path input, retry, redirect, auth or
 * follow-on requests. The disconnected inventory never requests anything.
 * Only the browser's ordinary response value collector survives section GC. */
#define _GNU_SOURCE
#include "src/net.c"
#include "src/worker_runtime.h"
#include "wire.h"
_Static_assert(FIELDS==LILT_MAX_CSP_FIELDS&&FIELD_BYTES==LILT_MAX_CSP_BYTES,"field budget");

typedef struct {GCancellable *cancel;uint32_t port;unsigned connecting,verified,sends;} Gate;
static int matches(GSocketAddress *peer,uint32_t port){
    if(!G_IS_INET_SOCKET_ADDRESS(peer))return 0;
    GInetSocketAddress *s=G_INET_SOCKET_ADDRESS(peer);
    GInetAddress *ip=g_inet_socket_address_get_address(s);
    const uint8_t expected[]={127,0,0,1};
    return g_inet_socket_address_get_port(s)==port&&
        g_inet_address_get_family(ip)==G_SOCKET_FAMILY_IPV4&&
        !memcmp(g_inet_address_to_bytes(ip),expected,sizeof expected);
}
static void verify_peer(SoupMessage *m,GSocketClientEvent event,GIOStream *stream,gpointer data){
    (void)m;
    if(event!=G_SOCKET_CLIENT_CONNECTING&&event!=G_SOCKET_CLIENT_CONNECTED)return;
    Gate *gate=data;
    g_autoptr(GSocketAddress) sa=G_IS_SOCKET_CONNECTION(stream)?
        g_socket_connection_get_remote_address(G_SOCKET_CONNECTION(stream),NULL):NULL;
    if(!matches(sa,gate->port))g_cancellable_cancel(gate->cancel);
    else if(event==G_SOCKET_CLIENT_CONNECTING){
        if(gate->connecting++)g_cancellable_cancel(gate->cancel);
    }else if(gate->connecting!=1||gate->verified++)g_cancellable_cancel(gate->cancel);
}
static void on_start(SoupMessage *m,gpointer data){
    Gate *gate=data;
    SoupMessageHeaders *h=soup_message_get_request_headers(m);
    if(++gate->sends!=1||!gate->verified||strcmp(soup_message_get_method(m),"GET")||
       soup_message_headers_get_one(h,"Authorization")||soup_message_headers_get_one(h,"Cookie")||
       soup_message_headers_get_one(h,"Proxy-Authorization")||soup_message_headers_get_one(h,"Range")||
       soup_message_headers_get_one(h,"Referer"))g_cancellable_cancel(gate->cancel);
}
static int header_copy(Envelope *e,unsigned char *buf,const char *value,uint32_t *extent,size_t limit){
    size_t n=strlen(value);
    if(!plain(value)||n>limit||n>CAP-e->total)return 0;
    memcpy(buf+e->total,value,n);*extent=(uint32_t)n;e->total+=*extent;
    return 1;
}
static int message(Envelope *e,unsigned char *buf,SoupMessageHeaders *res,size_t *declared){
    const char *ct=NULL,*cl=NULL,*te=NULL,*key,*value;
    SoupMessageHeadersIter iter;
    soup_message_headers_iter_init(&iter,res);
    while(soup_message_headers_iter_next(&iter,&key,&value)){
        if(!g_ascii_strcasecmp(key,"Content-Type")){if(ct)return 0;ct=value;}
        else if(!g_ascii_strcasecmp(key,"Content-Length")){if(cl)return 0;cl=value;}
        else if(!g_ascii_strcasecmp(key,"Transfer-Encoding")){if(te)return 0;te=value;}
        else if(!g_ascii_strcasecmp(key,"Content-Encoding")||!g_ascii_strcasecmp(key,"Content-Range")||
                !g_ascii_strcasecmp(key,"Refresh")||!g_ascii_strcasecmp(key,"Trailer")||
                !g_ascii_strcasecmp(key,"Location"))return 0;
    }
    if(!exact_type(ct)||!frame_type(e->http,cl,te,declared)||
       !header_copy(e,buf,ct,&e->ct,128)||
       (cl&&!header_copy(e,buf,cl,&e->cl,7))||(te&&!header_copy(e,buf,te,&e->te,7)))return 0;
    Response r={0};enforced_fields(&r,res);
    g_auto(GStrv) fields=response_policy_fields(&r);
    g_free(r.csp);
    if(!fields||!r.csp_count||r.csp_dropped||g_strv_length(fields)!=r.csp_count)return 0;
    e->count=r.csp_count;
    for(unsigned i=0;i<e->count;i++)
        if(!header_copy(e,buf,fields[i],e->length+i,FIELD_BYTES))return 0;
    return e->total+DIGEST<CAP&&*declared<=CAP-e->total-DIGEST;
}
static int read_doc(Envelope *e,const char *url,const char *certificate){
    g_autoptr(GTlsDatabase) trust=g_tls_file_database_new(certificate,NULL);
    if(!trust)return 3;
    g_autoptr(SoupSession) s=soup_session_new();
    soup_session_set_proxy_resolver(s,NULL);
    soup_session_set_tls_database(s,trust);
    soup_session_set_user_agent(s,ua_default());
    soup_session_set_timeout(s,7);
    soup_session_remove_feature_by_type(s,SOUP_TYPE_CONTENT_DECODER);
    soup_session_remove_feature_by_type(s,SOUP_TYPE_COOKIE_JAR);
    g_autoptr(GCancellable) cancel=g_cancellable_new();
    Gate gate={.cancel=cancel,.port=e->port};
    g_autoptr(SoupMessage) m=soup_message_new("GET",url);
    if(!m)return 3;
    soup_message_set_flags(m,SOUP_MESSAGE_NO_REDIRECT|SOUP_MESSAGE_DO_NOT_USE_AUTH_CACHE);
    g_signal_connect(m,"network-event",G_CALLBACK(verify_peer),&gate);
    g_signal_connect(m,"starting",G_CALLBACK(on_start),&gate);
    SoupMessageHeaders *h=soup_message_get_request_headers(m);
    soup_message_headers_replace(h,"Accept","text/html");
    soup_message_headers_replace(h,"Accept-Encoding","identity");
    if(!current_lease(&e->lease))return 4;
    g_autoptr(GInputStream) in=soup_session_send(s,m,cancel,NULL);
    if(!in||g_cancellable_is_cancelled(cancel)||gate.connecting!=1||gate.verified!=1||gate.sends!=1||
       !matches(soup_message_get_remote_address(m),e->port)||
       !soup_message_get_tls_peer_certificate(m)||soup_message_get_tls_peer_certificate_errors(m))return 5;
    g_autofree char *actual=g_uri_to_string(soup_message_get_uri(m));
    if(g_strcmp0(url,actual)||soup_message_get_status(m)!=200)return 6;
    e->status=200;
    switch(soup_message_get_http_version(m)){
    case SOUP_HTTP_1_0:e->http=H10;break;
    case SOUP_HTTP_1_1:e->http=H11;break;
    case SOUP_HTTP_2_0:e->http=H2;break;
    default:return 7;
    }
    g_autofree unsigned char *buf=g_malloc(CAP);
    size_t declared=0;
    if(!header_copy(e,buf,actual,&e->url,160)||
       !message(e,buf,soup_message_get_response_headers(m),&declared))return 8;
    size_t room=CAP-e->total-DIGEST;
    unsigned char *html=buf+e->total;
    for(;;){
        if(!current_lease(&e->lease))return 4;
        gssize n=g_input_stream_read(in,html+e->body,MIN(16384,room-e->body+1),cancel,NULL);
        if(n<0||(size_t)n>room-e->body)return 9;
        if(!n)break;
        e->body+=(uint32_t)n;
    }
    if(!e->body||(declared&&e->body!=declared)||!g_utf8_validate((char *)html,e->body,NULL)||
       !g_input_stream_close(in,cancel,NULL)||g_cancellable_is_cancelled(cancel)||gate.sends!=1)return 9;
    e->total+=e->body+DIGEST;
    memcpy(buf,e,sizeof *e);
    if(!current_lease(&e->lease)||!checksum(buf,e->total-DIGEST,buf+e->total-DIGEST)||
       transfer(buf,e->total,1)||!current_lease(&e->lease))return 10;
    return 0;
}
int main(int argc,char **argv){
    (void)protect;
    struct stat st;
    if(argc!=3||fstat(0,&st)||!S_ISFIFO(st.st_mode)||fstat(1,&st)||!S_ISFIFO(st.st_mode))return 2;
    const struct rlimit zero={0,0},cpu={4,4},mem={512u<<20,512u<<20};
    if(setrlimit(RLIMIT_CORE,&zero)||setrlimit(RLIMIT_FSIZE,&zero)||
       setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem))return 2;
    alarm(12);
    if(!*argv[1]||strlen(argv[1])>5||strspn(argv[1],"0123456789")!=strlen(argv[1]))return 2;
    Envelope e={.id=RESPONSE,.total=sizeof e,.port=(uint32_t)atoi(argv[1])};
    g_autofree char *target=private_address(e.port);
    unsigned char tail;
    if(!target||transfer(&e.lease,sizeof e.lease,0)||read(0,&tail,1)!=0||!current_lease(&e.lease))return 2;
    return read_doc(&e,target,argv[2]);
}
