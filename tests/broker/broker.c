/* One synthetic origin; only two immutable, predeclared HTTPS resources.
 * This harness never accepts a URL, scans a page for addresses, executes
 * scripts or forwards unchecked bytes. One aggregate cancellation/clock. */
#define _GNU_SOURCE
#include <gio/gio.h>
#include <libsoup/soup.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <poll.h>
#include <errno.h>
#include "src/resource_budget.h"
#include "tests/observer/observe.h"
#include "pinned.h"

#define ROOT "https://lilt.invalid"
#define CSP "default-src 'none'; script-src 'self' 'nonce-Qmx1ZQ=='; base-uri 'none'; object-src 'none'"
enum {
    SCOPE=20, TRANSPORT, STATUS, POLICY, LENGTH, DIGEST, CANCELLED, EXPIRED, IO_FAILURE
};
typedef struct {
    const char *url,*mime,*policy,*digest;
    guint32 size;
} Resource;
static const Resource expected[]={
    {ROOT"/lesson","text/html",CSP,PAGE_SHA,PAGE_BYTES},
    {ROOT"/next.js","text/javascript",NULL,SCRIPT_SHA,SCRIPT_BYTES}
};
typedef struct {
    GCancellable *cancel;
    gint stop;
} Receiver;
static gpointer watch_receiver(gpointer p){
    Receiver *r=p;
    struct pollfd ctl={.fd=STDIN_FILENO,.events=POLLIN};
    while(!g_atomic_int_get(&r->stop)){
        int n=poll(&ctl,1,15);
        if(!n||(n<0&&errno==EINTR))continue;
        /* A byte, HUP or error all mean the requester stopped. The
         * requester has no channel to expand scope or change a URL. */
        g_cancellable_cancel(r->cancel);break;
    }
    return NULL;
}
static gboolean matches(const guint8 *data,gsize n,const char *digest){
    g_autofree char *got=g_compute_checksum_for_data(G_CHECKSUM_SHA256,data,n);
    return got&&g_str_equal(got,digest);
}
/* Never rely on DNS, proxies or a URL redirect. TLS must validate the
 * requested HTTPS name, not the numeric address of the private fixture.
 * A connectable override in libsoup 3.0 can also change the TLS identity,
 * so the socket and TLS server name are set independently here. */
static int acquire(GTlsDatabase *db,ResourceBudget *budget,const Resource *file,guint16 port,GByteArray *out){
    if(!budget_open(budget)||file->size>budget->left)return LENGTH;
    budget->hops--;
    g_autoptr(GInetAddress) numeric=g_inet_address_new_from_string("127.0.0.1");
    g_autoptr(GSocketAddress) address=g_inet_socket_address_new(numeric,port);
    g_autoptr(GSocketClient) client=g_socket_client_new();
    g_socket_client_set_enable_proxy(client,FALSE);
    g_socket_client_set_timeout(client,2);
    g_autoptr(GSocketConnection) connection=g_socket_client_connect(client,
                    G_SOCKET_CONNECTABLE(address),budget->cancel,NULL);
    if(!connection)return TRANSPORT;
    g_autoptr(GSocketAddress) remote=g_socket_connection_get_remote_address(connection,NULL);
    if(!G_IS_INET_SOCKET_ADDRESS(remote))return SCOPE;
    GInetSocketAddress *ip=G_INET_SOCKET_ADDRESS(remote);
    if(g_inet_socket_address_get_port(ip)!=port||
       !g_inet_address_equal(g_inet_socket_address_get_address(ip),numeric))return SCOPE;
    g_autoptr(GSocketConnectable) identity=g_network_address_new("lilt.invalid",443);
    g_autoptr(GIOStream) tls=g_tls_client_connection_new(G_IO_STREAM(connection),identity,NULL);
    if(!tls)return TRANSPORT;
    GTlsConnection *peer=G_TLS_CONNECTION(tls);
    g_tls_connection_set_database(peer,db);
    if(g_tls_connection_get_database(peer)!=db||
       !g_tls_connection_handshake(peer,budget->cancel,NULL)||
       !g_tls_connection_get_peer_certificate(peer)||
       g_tls_connection_get_peer_certificate_errors(peer))return TRANSPORT;
    if(!g_str_has_prefix(file->url,ROOT"/"))return SCOPE;
    const char *path=file->url+strlen(ROOT);
    if(strcmp(path,"/lesson")&&strcmp(path,"/next.js"))return SCOPE;
    g_autofree char *request=g_strdup_printf(
        "GET %s HTTP/1.1\r\nHost: lilt.invalid\r\nConnection: close\r\n"
        "Accept: %s\r\nAccept-Encoding: identity\r\nUser-Agent: Lilt fixture transfer\r\n\r\n",
        path,file->mime);
    if(!g_output_stream_write_all(g_io_stream_get_output_stream(tls),request,strlen(request),
                                  NULL,budget->cancel,NULL))return TRANSPORT;
    /* At most 4096 header bytes on each of the two fixed connections.
     * Parse headers with libsoup. No automatic auth, cache, cookies, content
     * decoder or redirect handling. Only the declared body is accounted. */
    g_autoptr(GInputStream) stream=g_buffered_input_stream_new_sized(g_io_stream_get_input_stream(tls),4096);
    char header[4097];gsize length=0;
    while(length<sizeof header-1){
        if(g_input_stream_read(stream,&header[length],1,budget->cancel,NULL)!=1)return TRANSPORT;
        if(!header[length])return POLICY;
        length++;
        if(length>=4&&!memcmp(header+length-4,"\r\n\r\n",4))break;
    }
    if(length<4||memcmp(header+length-4,"\r\n\r\n",4))return LENGTH;
    header[length]=0;
    g_autoptr(SoupMessageHeaders) h=soup_message_headers_new(SOUP_MESSAGE_HEADERS_RESPONSE);
    guint code=0;
    if(!soup_headers_parse_response(header,(int)length,h,NULL,&code,NULL)||code!=200)return STATUS;
    if(g_strcmp0(soup_message_headers_get_list(h,"Content-Type"),file->mime)||
       g_strcmp0(soup_message_headers_get_list(h,"Content-Security-Policy"),file->policy)||
       g_strcmp0(soup_message_headers_get_list(h,"X-Content-Type-Options"),"nosniff"))return POLICY;
    const char *const forbidden[]={"Location","Refresh","Set-Cookie","Content-Encoding",
        "Transfer-Encoding","Content-Range","Permissions-Policy","Link","WWW-Authenticate"};
    for(guint i=0;i<G_N_ELEMENTS(forbidden);i++)
        if(soup_message_headers_get_one(h,forbidden[i]))return POLICY;
    if(soup_message_headers_get_content_length(h)!=file->size)return LENGTH;
    guint8 buffer[MAX(PAGE_BYTES,SCRIPT_BYTES)];
    gsize have=0;
    while(have<file->size){
        gssize n=g_input_stream_read(stream,buffer+have,file->size-have,budget->cancel,NULL);
        if(n<=0||!budget_charge(budget,n))return LENGTH;
        have+=(gsize)n;
    }
    if(g_buffered_input_stream_get_available(G_BUFFERED_INPUT_STREAM(stream)))return LENGTH;
    if(!matches(buffer,have,file->digest))return DIGEST;
    const guint32 lengths[6]={200,0,strlen(file->url),strlen(file->mime),file->policy?strlen(file->policy):0,file->size};
    g_byte_array_append(out,(const guint8 *)lengths,sizeof lengths);
    g_byte_array_append(out,(const guint8 *)file->url,lengths[2]);
    g_byte_array_append(out,(const guint8 *)file->mime,lengths[3]);
    if(lengths[4])g_byte_array_append(out,(const guint8 *)file->policy,lengths[4]);
    g_byte_array_append(out,buffer,have);
    return 0;
}
static int run(guint16 port,GTlsDatabase *db){
    g_autoptr(GCancellable) stop=g_cancellable_new();
    Receiver receiver={.cancel=stop};
    GThread *listener=g_thread_try_new("lilt-observer-stop",watch_receiver,&receiver,NULL);
    if(!listener)return CANCELLED;
    ResourceBudget budget;
    budget_start(&budget,stop,1500000,PAGE_BYTES+SCRIPT_BYTES,G_N_ELEMENTS(expected));
    ObserverInput head={OBS_MAGIC,OBS_VERSION,TRANSFER_BYTES-sizeof head,G_N_ELEMENTS(expected)};
    g_autoptr(GByteArray) data=g_byte_array_sized_new(TRANSFER_BYTES);
    g_byte_array_append(data,(const guint8 *)&head,sizeof head);
    int status=0;
    for(guint i=0;!status&&i<G_N_ELEMENTS(expected);i++)
        status=acquire(db,&budget,&expected[i],port,data);
    if(!status&&(budget.left||budget.hops||data->len!=TRANSFER_BYTES||
                !matches(data->data,data->len,TRANSFER_SHA)))status=DIGEST;
    if(!budget_finish(&budget))status=EXPIRED;
    g_atomic_int_set(&receiver.stop,1);
    g_thread_join(listener);
    if(g_cancellable_is_cancelled(stop))return CANCELLED;
    if(status)return status;
    /* No bytes are emitted on a partial transfer or failed policy. The
     * harness independently checks the sealed packet again before feeding. */
    if(data->len>PIPE_BUF||write(1,data->data,data->len)!=(ssize_t)data->len)return IO_FAILURE;
    return 0;
}
int main(int argc,char **argv){
    struct stat st;
    if(argc!=2||!argv[1][0]||strlen(argv[1])>5||
       strspn(argv[1],"0123456789")!=strlen(argv[1])||
       fstat(0,&st)||!S_ISFIFO(st.st_mode)||fstat(1,&st)||!S_ISFIFO(st.st_mode))return SCOPE;
    unsigned long port=strtoul(argv[1],NULL,10);
    if(port<1024||port>65535)return SCOPE;
    /* A private temporary trust store. Never modify the system trust store. */
    g_autofree char *root=g_canonicalize_filename("root.pem",NULL);
    if(!root||lstat(root,&st)||!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||st.st_size>8192)return SCOPE;
    g_autoptr(GTlsDatabase) db=g_tls_file_database_new(root,NULL);
    if(!db)return TRANSPORT;
    return run((guint16)port,db);
}
