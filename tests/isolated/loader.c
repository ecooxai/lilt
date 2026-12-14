/* Fixed, anonymous, ordinary HTTPS GETs. No page-supplied request authority.
 * Only a verified 200 UTF-8 HTML response can enter the disconnected VM.
 * The VM cannot reach this broker and the broker never evaluates the body. */
#define _GNU_SOURCE
#include <gio/gio.h>
#include <libsoup/soup.h>
#include <string.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include "src/identity.h"
#include "tests/observer/observe.h"
#include "targets.h"

static gboolean public_endpoint(GSocketAddress *sa){
    if(!G_IS_INET_SOCKET_ADDRESS(sa)||g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(sa))!=443)return FALSE;
    GInetAddress *ip=g_inet_socket_address_get_address(G_INET_SOCKET_ADDRESS(sa));
    if(g_inet_address_get_is_any(ip)||g_inet_address_get_is_link_local(ip)||g_inet_address_get_is_loopback(ip)||
       g_inet_address_get_is_site_local(ip)||g_inet_address_get_is_multicast(ip))return FALSE;
    const guint8 *b=g_inet_address_to_bytes(ip);
    if(g_inet_address_get_family(ip)==G_SOCKET_FAMILY_IPV6)
        return (b[0]&0xe0)==0x20&&!(b[0]==0x20&&b[1]==0x01&&b[2]==0x0d&&b[3]==0xb8);
    return b[0]&&b[0]<224&&!(b[0]==100&&b[1]>=64&&b[1]<=127)&&
        !(b[0]==192&&b[1]==0&&(b[2]==0||b[2]==2))&&
        !(b[0]==198&&(b[1]==18||b[1]==19||(b[1]==51&&b[2]==100)))&&
        !(b[0]==203&&b[1]==0&&b[2]==113);
}
static void checking(SoupMessage *msg,GSocketClientEvent event,GIOStream *stream,gpointer data){
    (void)msg;
    if(event!=G_SOCKET_CLIENT_CONNECTING&&event!=G_SOCKET_CLIENT_CONNECTED)return;
    if(!G_IS_SOCKET_CONNECTION(stream)){g_cancellable_cancel(data);return;}
    g_autoptr(GSocketAddress) peer=g_socket_connection_get_remote_address(G_SOCKET_CONNECTION(stream),NULL);
    if(event==G_SOCKET_CLIENT_CONNECTING&&!peer)return;
    if(!public_endpoint(peer))g_cancellable_cancel(data);
}
static int push(const void *data,gsize len){
    const guint8 *next=data;
    while(len){
        ssize_t n=write(1,next,len);if(n<=0)return 0;
        next+=n;len-=n;
    }
    return 1;
}
int main(int argc,char **argv){
    struct stat st;
    if(argc!=2||fstat(1,&st)||!S_ISFIFO(st.st_mode))return 2;
    const struct rlimit zero={0,0},cpu={4,4},mem={512u*1024*1024,512u*1024*1024};
    if(setrlimit(RLIMIT_CORE,&zero)||setrlimit(RLIMIT_FSIZE,&zero)||
       setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem))return 3;
    alarm(12);
    const char *url=NULL;
    if(!strcmp(argv[1],"watch"))url=pages[0];
    if(!strcmp(argv[1],"search"))url=pages[1];
    if(!url)return 4;
    g_autoptr(SoupSession) s=soup_session_new();
    soup_session_set_proxy_resolver(s,NULL);
    soup_session_set_user_agent(s,ua_default());
    soup_session_set_timeout(s,7);
    soup_session_remove_feature_by_type(s,SOUP_TYPE_CONTENT_DECODER);
    soup_session_remove_feature_by_type(s,SOUP_TYPE_COOKIE_JAR);
    g_autoptr(GCancellable) cancel=g_cancellable_new();
    g_autoptr(SoupMessage) m=soup_message_new("GET",url);
    if(!m)return 5;
    soup_message_set_flags(m,SOUP_MESSAGE_NO_REDIRECT|SOUP_MESSAGE_DO_NOT_USE_AUTH_CACHE);
    g_signal_connect(m,"network-event",G_CALLBACK(checking),cancel);
    SoupMessageHeaders *hdr=soup_message_get_request_headers(m);
    soup_message_headers_replace(hdr,"Accept","text/html");
    soup_message_headers_replace(hdr,"Accept-Encoding","identity");
    g_autoptr(GInputStream) str=soup_session_send(s,m,cancel,NULL);
    if(!str||g_cancellable_is_cancelled(cancel))return 6;
    if(!public_endpoint(soup_message_get_remote_address(m))||
       !soup_message_get_tls_peer_certificate(m)||soup_message_get_tls_peer_certificate_errors(m))return 7;
    if(soup_message_get_status(m)!=200)return 8;
    SoupMessageHeaders *res=soup_message_get_response_headers(m);
    GHashTable *opts=NULL;
    const char *mime=soup_message_headers_get_content_type(res,&opts);
    const char *enc=opts?g_hash_table_lookup(opts,"charset"):NULL;
    gboolean ok_encoding=!enc||!g_ascii_strcasecmp(enc,"utf-8")||!g_ascii_strcasecmp(enc,"utf8");
    if(opts)g_hash_table_unref(opts);
    if(!ok_encoding)return 15;
    if(!mime||g_ascii_strcasecmp(mime,"text/html")||soup_message_headers_get_one(res,"Content-Encoding")||
       soup_message_headers_get_one(res,"Refresh"))return 9;
    const char *csp=soup_message_headers_get_list(res,"Content-Security-Policy");
    if(!csp)csp="";
    if(strlen(csp)>16384||!g_utf8_validate(csp,-1,NULL))return 10;
    const guint32 meta[]={200,0,strlen(url),strlen(mime),strlen(csp),0};
    gsize cap=MAX_TRANSCRIPT-sizeof meta-strlen(url)-strlen(mime)-strlen(csp);
    goffset expected=soup_message_headers_get_content_length(res);
    if(expected>(goffset)cap)return 11;
    g_autofree guint8 *buf=g_malloc(cap+1);
    gsize used=0;
    while(used<=cap){
        gssize n=g_input_stream_read(str,buf+used,MIN(16384,cap+1-used),cancel,NULL);
        if(n<0)return 12;
        if(!n)break;
        used+=n;
    }
    if(!used||used>cap||(expected>0&&used!=(gsize)expected)||!g_utf8_validate((char *)buf,used,NULL))return 13;
    const ObserverInput in={OBS_MAGIC,OBS_VERSION,sizeof meta+strlen(url)+strlen(mime)+strlen(csp)+used,1};
    guint32 length=used;
    if(!push(&in,sizeof in)||!push(meta,sizeof meta-sizeof length)||!push(&length,sizeof length)||
       !push(url,strlen(url))||!push(mime,strlen(mime))||!push(csp,strlen(csp))||!push(buf,used))return 14;
    return 0;
}
