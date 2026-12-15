/* No VM, page parser, ambient proxy, origin parameters or redirect logic.
 * One standard HTTP/1.1 connection over a normally verified GIO TLS stream.
 * The controlled loopback build and fixed-origin build are mutually exclusive.
 * This permits inspecting final framing without a session API that hides
 * unannounced trailers. The ordinary header collector still receives each
 * parsed value separately, with byte-for-byte checks on enforced fields. */
#define _GNU_SOURCE
#include "src/net.c"
#include "src/worker_runtime.h"
#include "wire.h"
#include "peer.h"
#include "extract.h"

enum { HEADER_CAP=64*1024, COLUMNS=128, CHUNKS=4096 };
typedef struct {
    GInputStream *stream;
    const Lease *lease;
    unsigned char buf[8192];
    size_t next,used,received;
} Reader;
static int fill(Reader *r){
    if(r->next<r->used)return 1;
    if(!current_lease(r->lease)||r->received>=CAP)return 0;
    gssize n=g_input_stream_read(r->stream,r->buf,MIN(sizeof r->buf,CAP-r->received),NULL,NULL);
    if(n<=0)return 0;
    r->next=0;r->used=n;r->received+=(size_t)n;return 1;
}
static int line(Reader *r,char *dst,size_t cap){
    size_t i=0;
    for(;;){
        if(!fill(r))return 0;
        unsigned char c=r->buf[r->next++];
        if(c=='\r'){
            if(!fill(r)||r->buf[r->next++]!='\n')return 0;
            dst[i]=0;return 1;
        }
        if(i+1>=cap||(c<32&&c!='\t')||c>=127)return 0;
        dst[i++]=(char)c;
    }
}
static int take(Reader *r,unsigned char *dest,size_t length){
    while(length){
        if(!fill(r))return 0;
        size_t n=MIN(length,r->used-r->next);
        memcpy(dest,r->buf+r->next,n);
        dest+=n;r->next+=n;length-=n;
    }
    return 1;
}
static int read_headers(Reader *r,Envelope *e,unsigned char *out,size_t *expected){
    char row[FIELD_BYTES+128],original_type[129]={0},framing[8]={0};
    if(!line(r,row,sizeof row)||strncmp(row,"HTTP/1.1 200 ",13))return 6;
    e->status=200;e->http=H11;
    g_autoptr(SoupMessageHeaders) headers=soup_message_headers_new(SOUP_MESSAGE_HEADERS_RESPONSE);
    g_auto(GStrv) original=g_new0(char *,FIELDS+1);
    unsigned count=0,types=0,lengths=0,codings=0;
    size_t aggregate=strlen(row)+2,begin=e->total;
    for(unsigned i=0;;i++){
        if(i>=COLUMNS||!line(r,row,sizeof row))return 8;
        aggregate+=strlen(row)+2;
        if(aggregate>HEADER_CAP)return 8;
        if(!*row)break;
        char *colon=strchr(row,':');
        if(!colon||colon==row)return 8;
        *colon=0;
        for(const char *s=row;*s;s++)
            if(!g_ascii_isalnum(*s)&&!strchr("!#$%&'*+-.^_\x60|~",*s))return 8;
        char *v=colon+1;
        v+=strspn(v," \t");
        size_t n=strlen(v);
        while(n&&(v[n-1]==' '||v[n-1]=='\t'))v[--n]=0;
        if(!g_ascii_strcasecmp(row,"Content-Security-Policy")){
            if(!n||count==FIELDS)return 8;
            original[count++]=g_strdup(v);
        }else if(!g_ascii_strcasecmp(row,"Content-Type")){
            if(types++||!exact_type(v))return 8;
            memcpy(original_type,v,n+1);
        }else if(!g_ascii_strcasecmp(row,"Content-Length")){
            if(lengths++||codings||!n||n>7)return 8;
            memcpy(framing,v,n+1);
        }else if(!g_ascii_strcasecmp(row,"Transfer-Encoding")){
            if(codings++||lengths||g_ascii_strcasecmp(v,"chunked"))return 8;
            memcpy(framing,v,n+1);
        }else if(!g_ascii_strcasecmp(row,"Refresh")||!g_ascii_strcasecmp(row,"Content-Range")||
                 !g_ascii_strcasecmp(row,"Content-Encoding")||!g_ascii_strcasecmp(row,"Location")||
                 !g_ascii_strcasecmp(row,"Trailer"))return 8;
        else continue; /* Exclude cookies and unrelated metadata, never reissue it. */
        soup_message_headers_append(headers,row,v);
    }
    if(!count||types!=1||lengths+codings!=1)return 8;
    if(!message(e,out,headers,expected)||count!=e->count||e->ct!=strlen(original_type)||
       memcmp(out+begin,original_type,e->ct)||e->cl+e->te!=strlen(framing)||
       !!e->cl!=!!lengths||!!e->te!=!!codings||memcmp(out+begin+e->ct,framing,e->cl+e->te))return 8;
    size_t cursor=begin+e->ct+e->cl+e->te;
    for(unsigned i=0;i<count;i++){
        if(e->length[i]!=strlen(original[i])||memcmp(original[i],out+cursor,e->length[i]))return 8;
        cursor+=e->length[i];
    }
    return cursor==e->total?0:8;
}
static int read_body(Reader *r,Envelope *e,unsigned char *out,size_t length){
    unsigned char *html=out+e->total;
    size_t room=CAP-e->total-DIGEST;
    if(length){
        if(length>room||!take(r,html,length))return 0;
        e->body=(uint32_t)length;
    }else{
        if(!e->te)return 0;
        for(unsigned i=0;;i++){
            char row[9];
            if(i>=CHUNKS||!line(r,row,sizeof row)||!*row)return 0;
            size_t n=0;
            for(const char *s=row;*s;s++){
                int hex=g_ascii_xdigit_value(*s);
                if(hex<0)return 0;
                n=n*16u+(unsigned)hex;
                if(n>room-e->body)return 0;
            }
            /* The zero chunk must be followed immediately by the empty
             * line. Reject even unannounced trailers, not just Trailer. */
            if(!n){if(!line(r,row,sizeof row)||*row)return 0;break;}
            if(!take(r,html+e->body,n)||!line(r,row,sizeof row)||*row)return 0;
            e->body+=(uint32_t)n;
        }
    }
    /* No further message is solicited. No EOF-delimited transfer allowed. */
    return e->body&&r->next==r->used&&g_utf8_validate((const char *)html,e->body,NULL);
}
static int confirmed(GSocket *s,GInetAddress *peer,guint port){
    g_autoptr(GSocketAddress) sa=g_socket_get_remote_address(s,NULL);
    if(!G_IS_INET_SOCKET_ADDRESS(sa))return 0;
    GInetSocketAddress *i=G_INET_SOCKET_ADDRESS(sa);
    GInetAddress *ip=g_inet_socket_address_get_address(i);
    return g_inet_socket_address_get_port(i)==port&&permitted_address(ip)&&g_inet_address_equal(ip,peer);
}
static GInetAddress *choose(void){
#ifdef LILT_WATCH_FIELDS
    g_autoptr(GResolver) resolver=g_resolver_get_default();
    GList *ips=g_resolver_lookup_by_name_with_flags(resolver,FIELD_HOST,
                     G_RESOLVER_NAME_LOOKUP_FLAGS_IPV4_ONLY,NULL,NULL);
    if(!ips)return NULL;
    GInetAddress *first=g_object_ref(ips->data);
    g_resolver_free_addresses(ips);return first;
#else
    return g_inet_address_new_from_string(FIELD_HOST);
#endif
}
static int collect(Envelope *e,const char *url,const char *certificate){
    g_autoptr(GInetAddress) ip=choose();
    if(!permitted_address(ip)||!current_lease(&e->lease))return 3;
    g_autoptr(GSocketAddress) address=g_inet_socket_address_new(ip,e->port);
    g_autoptr(GSocket) socket=g_socket_new(G_SOCKET_FAMILY_IPV4,G_SOCKET_TYPE_STREAM,G_SOCKET_PROTOCOL_TCP,NULL);
    if(!socket)return 3;
    g_socket_set_timeout(socket,7);
    if(!g_socket_connect(socket,address,NULL,NULL)||!confirmed(socket,ip,e->port))return 4;
    g_autoptr(GSocketConnection) raw=g_socket_connection_factory_create_connection(socket);
    g_autoptr(GSocketConnectable) identity=g_network_address_new(FIELD_HOST,e->port);
    g_autoptr(GIOStream) stream=g_tls_client_connection_new(G_IO_STREAM(raw),identity,NULL);
    if(!stream||!current_lease(&e->lease))return 5;
    GTlsConnection *tls=G_TLS_CONNECTION(stream);
#ifdef LILT_PRIVATE_FIELDS
    g_autoptr(GTlsDatabase) db=g_tls_file_database_new(certificate,NULL);
    if(!db)return 5;
    g_tls_connection_set_database(tls,db);
    g_autofree char *host=g_strdup_printf(FIELD_HOST ":%u",e->port);
#else
    if(certificate||e->port!=443)return 5;
    const char *host=FIELD_HOST;
#endif
    const char *protocols[]={"http/1.1",NULL};
    g_tls_connection_set_advertised_protocols(tls,protocols);
    if(!g_tls_connection_handshake(tls,NULL,NULL)||!g_tls_connection_get_peer_certificate(tls)||
       g_tls_connection_get_peer_certificate_errors(tls)||!confirmed(socket,ip,e->port))return 5;
    const char *protocol=g_tls_connection_get_negotiated_protocol(tls);
    if((protocol&&strcmp(protocol,"http/1.1"))||!current_lease(&e->lease))return 5;
    /* The only request string in the collector. No page or CLI fields. */
    g_autofree char *request=g_strdup_printf("GET " FIELD_DOCUMENT " HTTP/1.1\r\nHost: %s\r\n"
                   "User-Agent: %s\r\nAccept: text/html\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n",
                   host,ua_default());
    GOutputStream *output=g_io_stream_get_output_stream(stream);
    size_t n=0;
    if(!g_output_stream_write_all(output,request,strlen(request),&n,NULL,NULL)||n!=strlen(request)||
       !g_output_stream_flush(output,NULL,NULL))return 7;
    g_autofree unsigned char *buf=g_malloc(CAP);
    Reader reader={.stream=g_io_stream_get_input_stream(stream),.lease=&e->lease};
    size_t expected=0;
    if(!header_copy(e,buf,url,&e->url,160))return 8;
    int status=read_headers(&reader,e,buf,&expected);
    if(status)return status;
    if(!read_body(&reader,e,buf,expected)||!confirmed(socket,ip,e->port)||!current_lease(&e->lease))return 9;
    e->total+=e->body+DIGEST;
    memcpy(buf,e,sizeof *e);
    if(!checksum(buf,e->total-DIGEST,buf+e->total-DIGEST)||
       !current_lease(&e->lease)||transfer(buf,e->total,1)||!current_lease(&e->lease))return 10;
    return 0;
}
int main(int argc,char **argv){
    (void)protect;(void)argv;
    struct stat st;
    if(fstat(0,&st)||!S_ISFIFO(st.st_mode)||fstat(1,&st)||!S_ISFIFO(st.st_mode))return 2;
    const struct rlimit zero={0,0},cpu={4,4},mem={512u<<20,512u<<20};
    if(setrlimit(RLIMIT_CORE,&zero)||setrlimit(RLIMIT_FSIZE,&zero)||
       setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem))return 2;
    alarm(12);
    Envelope e={.id=RESPONSE,.total=sizeof e};
#ifdef LILT_WATCH_FIELDS
    if(argc!=1)return 2;
    e.port=443;
    const char *certificate=NULL;
#else
    if(argc!=3||!*argv[1]||strlen(argv[1])>5||strspn(argv[1],"0123456789")!=strlen(argv[1]))return 2;
    e.port=(uint32_t)atoi(argv[1]);const char *certificate=argv[2];
#endif
    g_autofree char *target=document_address(e.port);
    unsigned char tail;
    if(!target||transfer(&e.lease,sizeof e.lease,0)||read(0,&tail,1)!=0||!current_lease(&e.lease))return 2;
    return collect(&e,target,certificate);
}
