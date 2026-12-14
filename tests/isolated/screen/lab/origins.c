/* Two ephemeral loopback HTTPS authorities. This test-only binary has
 * only fixed page/data plans and a fresh in-memory TLS identity.
 * The browser never gets the private keys, or a way to select a URL. */
#define _GNU_SOURCE
#include "contract.h"
#include "build/isolated/screen/lab-data.h"
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <openssl/ec.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static int exact(void *buf,size_t n,int out){
    unsigned char *p=buf;
    while(n){
        ssize_t r=out?write(1,p,n):read(0,p,n);
        if(r<0&&errno==EINTR)continue;
        if(r<=0)return 0;
        p+=r;n-=r;
    }
    return 1;
}
static int send_info(Record h){return exact(&h,sizeof h,1);}
static int extension(X509 *cert,int nid,const char *value){
    X509_EXTENSION *e=X509V3_EXT_conf_nid(NULL,NULL,nid,value);
    if(!e)return 0;
    int ok=X509_add_ext(cert,e,-1);
    X509_EXTENSION_free(e);
    return ok;
}
static X509 *issue(EVP_PKEY *key,X509 *issuer,EVP_PKEY *signer){
    X509 *cert=X509_new();
    if(!cert)return NULL;
    int ca=!issuer;
    X509_NAME *subj=X509_get_subject_name(cert);
    const char *cn=ca?"Lilt ephemeral private fixture authority":"Lilt local test";
    if(!subj||!X509_set_version(cert,2)||
       !ASN1_INTEGER_set(X509_get_serialNumber(cert),ca?1:2)||
       !X509_gmtime_adj(X509_getm_notBefore(cert),-60)||
       !X509_gmtime_adj(X509_getm_notAfter(cert),600)||
       !X509_NAME_add_entry_by_txt(subj,"CN",MBSTRING_ASC,(const unsigned char *)cn,-1,-1,0)||
       !X509_set_issuer_name(cert,ca?subj:X509_get_subject_name(issuer))||
       !X509_set_pubkey(cert,key)||
       !extension(cert,NID_basic_constraints,ca?"critical,CA:TRUE,pathlen:0":"critical,CA:FALSE")||
       !extension(cert,NID_key_usage,ca?"critical,keyCertSign":"critical,digitalSignature")||
       (!ca&&(!extension(cert,NID_subject_alt_name,"IP:127.0.0.1")||
              !extension(cert,NID_ext_key_usage,"serverAuth")))||
       !X509_sign(cert,signer,EVP_sha256())){
        X509_free(cert);return NULL;
    }
    return cert;
}
static SSL_CTX *authority(void){
    EVP_PKEY *issuer=EVP_EC_gen("prime256v1"),*key=EVP_EC_gen("prime256v1");
    X509 *root=issuer?issue(issuer,NULL,issuer):NULL;
    X509 *leaf=root&&key?issue(key,root,issuer):NULL;
    SSL_CTX *ctx=SSL_CTX_new(TLS_server_method());
    int ready=ctx&&leaf&&SSL_CTX_set_min_proto_version(ctx,TLS1_2_VERSION)&&
              SSL_CTX_use_certificate(ctx,leaf)&&SSL_CTX_use_PrivateKey(ctx,key)&&
              SSL_CTX_check_private_key(ctx);
    if(ready){
        int out=open("root.pem",O_EXCL|O_WRONLY|O_CLOEXEC|O_CREAT|O_NOFOLLOW,0600);
        BIO *pem=out>=0?BIO_new_fd(out,BIO_NOCLOSE):NULL;
        ready=pem&&PEM_write_bio_X509(pem,root)&&BIO_flush(pem)>0;
        BIO_free(pem);
        if(out>=0&&close(out))ready=0;
    }
    X509_free(root);X509_free(leaf);
    EVP_PKEY_free(issuer);EVP_PKEY_free(key);
    if(!ready){SSL_CTX_free(ctx);return NULL;}
    return ctx;
}
static int listen_loopback(unsigned *port){
    int fd=socket(AF_INET,SOCK_STREAM|SOCK_CLOEXEC,0);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    socklen_t n=sizeof addr;
    if(fd<0||bind(fd,(struct sockaddr *)&addr,n)||listen(fd,1)||
       getsockname(fd,(struct sockaddr *)&addr,&n)||ntohs(addr.sin_port)<1024)return -1;
    *port=ntohs(addr.sin_port);
    return fd;
}
static int receive_http(SSL *ssl,const char *path,const char *host,const char *origin){
    /* This is a finite fixture, not a general HTTP parser. One exact,
     * bodyless GET per TLS session, no credentials or persistent sessions. */
    char buf[4096]={0};
    size_t n=0;
    while(n<sizeof buf-1){
        size_t k;
        if(!SSL_read_ex(ssl,buf+n,sizeof buf-1-n,&k)||!k||memchr(buf+n,0,k))return 0;
        n+=k;
        if(strstr(buf,"\r\n\r\n"))break;
    }
    if(n<4||memcmp(buf+n-4,"\r\n\r\n",4))return 0;
    g_auto(GStrv) lines=g_strsplit(buf,"\r\n",48);
    g_autofree char *route=g_strdup_printf("GET %s HTTP/1.1",path);
    if(!lines||g_strcmp0(lines[0],route))return 0;
    int hosts=0,origins=0;
    for(unsigned i=1;lines[i]&&*lines[i];i++){
        char *colon=strchr(lines[i],':');
        if(!colon||colon==lines[i])return 0;
        *colon++=0;
        for(char *p=lines[i];*p;p++)if(!g_ascii_isalnum(*p)&&*p!='-')return 0;
        const char *value=g_strstrip(colon);
        if(!g_ascii_strcasecmp(lines[i],"Host")){
            if(hosts++||strcmp(value,host))return 0;
        }else if(!g_ascii_strcasecmp(lines[i],"Origin")){
            if(origins++||!origin||strcmp(value,origin))return 0;
        }else if(!g_ascii_strcasecmp(lines[i],"Cookie")||!g_ascii_strcasecmp(lines[i],"Referer")||
                 !g_ascii_strcasecmp(lines[i],"Range")||!g_ascii_strcasecmp(lines[i],"Authorization")||
                 !g_ascii_strcasecmp(lines[i],"Proxy-Authorization")||
                 !g_ascii_strcasecmp(lines[i],"Transfer-Encoding")||
                 !g_ascii_strcasecmp(lines[i],"Content-Length"))return 0;
    }
    return hosts==1&&origins==!!origin;
}
typedef struct {
    Plan plan;
    unsigned mode,received;
    SSL_CTX *ctx;
    int port[2];
} Fixture;
static int exchange(Fixture *s,SSL *ssl,unsigned slot){
    const Plan *p=&s->plan;
    unsigned profile=p->boot.c;
    int movie=is_movie(profile);
    gboolean peer=slot>=2&&!is_catalog(profile);
    unsigned piece=peer?slot-2:0;
    char path[80],extra[384]={0},header[768],html[PAGE_MAX];
    const void *content;
    const char *type;
    size_t size;
    if(is_catalog(profile)){
        if(slot>2)return 0;
        const char *uri=!slot?p->article:slot==1?p->asset:p->second;
        if(!g_str_has_prefix(uri,p->site))return 0;
        g_strlcpy(path,uri+strlen(p->site),sizeof path);
        if(!slot){
            content=profile==CATALOG?catalog_home:catalog_results;
            size=profile==CATALOG?sizeof catalog_home:sizeof catalog_results;
            type="text/html";
            g_snprintf(extra,sizeof extra,"Content-Security-Policy: %s\r\n",p->policy);
        }else{
            content=slot==1?catalog_view:catalog_model;
            size=slot==1?sizeof catalog_view:sizeof catalog_model;
            type="text/javascript";
        }
    }else if(!slot){
        g_strlcpy(path,movie?"/film":"/lesson",sizeof path);
        const unsigned char *head=movie?film_a:scene_a,*tail=movie?film_b:scene_b;
        size_t before=movie?sizeof film_a:sizeof scene_a,after=movie?sizeof film_b:sizeof scene_b;
        size_t uri=strlen(p->resource);
        if(before+uri+after>sizeof html)return 0;
        memcpy(html,head,before);memcpy(html+before,p->resource,uri);
        memcpy(html+before+uri,tail,after);size=before+uri+after;
        content=html;type="text/html";
        g_snprintf(extra,sizeof extra,"Content-Security-Policy: %s\r\n",p->policy);
    }else if(slot==1){
        g_strlcpy(path,movie?"/film.js":"/actions.js",sizeof path);
        content=movie?film_js:scene_js;size=movie?sizeof film_js:sizeof scene_js;type="text/javascript";
    }else{
        if(movie){
            if(piece>=FILM_PARTS)return 0;
            g_snprintf(path,sizeof path,"/%s/%u",profile==STREAM?"stream":"part",piece);
            content=(profile==STREAM?progressive:sealed)+piece*total_bytes(profile)/FILM_PARTS;
            size=part_size(profile,piece);type="video/mp4";
            g_snprintf(extra,sizeof extra,"ETag: %s\r\n",profile==STREAM?STREAM_TAG:FILM_TAG);
        }else{
            g_strlcpy(path,"/tone",sizeof path);
            const char *reply=s->mode==GOLD?"{\"palette\":\"gold\"}":"{\"palette\":\"mint\"}";
            content=reply;size=strlen(reply);type="application/json";
        }
        if(!(s->mode==DENY&&piece==STREAM_HEAD)){
            size_t pos=strlen(extra);
            g_snprintf(extra+pos,sizeof extra-pos,"Access-Control-Allow-Origin: %s\r\n",p->site);
        }
    }
    if(!receive_http(ssl,path,(peer?p->peer:p->site)+8,peer?p->site:NULL))return 0;
    s->received++;
    if(peer&&s->mode==SLOW&&piece==STREAM_HEAD){
        if(!send_info(rec(p->boot,HELD,slot,0,0,0,0)))return 0;
        /* No response, no timer-driven release. A trusted cancellation
         * must have reaped the network peer before sending STOP. */
        return 2;
    }
    int len=g_snprintf(header,sizeof header,"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n"
        "Content-Type: %s\r\nConnection: close\r\nCache-Control: no-store\r\n%s\r\n",size,type,extra);
    size_t k;
    return len>0&&len<(int)sizeof header&&SSL_write_ex(ssl,header,(size_t)len,&k)&&
            k==(size_t)len&&SSL_write_ex(ssl,content,size,&k)&&k==size;
}
static int stop_signal(const Fixture *s){
    Record m;
    return exact(&m,sizeof m,0)&&match(m,s->plan.boot,SERVER_STOP,s->received)&&empty(m);
}
static int serve(Fixture *s){
    unsigned count=!is_movie(s->plan.boot.c)?3:(s->mode==SLOW||s->mode==DENY)?7:2+FILM_PARTS;
    for(unsigned i=0;i<count;i++){
        struct pollfd fds[]={{s->port[i>=2&&!is_catalog(s->plan.boot.c)],POLLIN,0},{0,POLLIN,0}};
        if(poll(fds,2,3800)<=0||!(fds[0].revents&POLLIN)||fds[1].revents)return 0;
        struct sockaddr_in addr;socklen_t n=sizeof addr;
        int fd=accept4(fds[0].fd,(struct sockaddr *)&addr,&n,SOCK_CLOEXEC);
        if(fd<0||addr.sin_addr.s_addr!=htonl(INADDR_LOOPBACK))return 0;
        struct timeval limit={.tv_sec=2};
        SSL *ssl=SSL_new(s->ctx);
        int ok=ssl&&setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit)==0&&
          setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&limit,sizeof limit)==0&&
          SSL_set_fd(ssl,fd)&&SSL_accept(ssl)==1?exchange(s,ssl,i):0;
        if(ok==2)ok=stop_signal(s)?2:0;
        if(ok==1)SSL_shutdown(ssl);
        SSL_free(ssl);close(fd);
        if(!ok)return 0;
    }
    if(s->mode!=SLOW&&!stop_signal(s))return 0;
    struct pollfd fds[]={{s->port[0],POLLIN,0},{s->port[1],POLLIN,0}};
    if(poll(fds,2,0)!=0)return 0;
    return send_info(rec(s->plan.boot,SERVER_DONE,s->received,0,0,0,0));
}
int main(int argc,char **argv){
    (void)argv;
    alarm(9);signal(SIGPIPE,SIG_IGN);
    struct stat dir;
    const struct rlimit core={0,0},cpu={2,2},mem={256u*1024*1024,256u*1024*1024};
    if(argc!=1||setrlimit(RLIMIT_CORE,&core)||setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem)||
       stat(".",&dir)||dir.st_uid!=geteuid()||(dir.st_mode&077))return 2;
    Record m;
    if(!exact(&m,sizeof m,0)||!match(m,m,INIT,0)||m.a||m.b||!valid_case(m.c,m.d))return 3;
    Fixture s={.mode=m.d};m.d=0;
    s.ctx=authority();
    if(!s.ctx)return 4;
    s.port[0]=listen_loopback(&m.a);s.port[1]=listen_loopback(&m.b);
    if(s.port[0]<0||s.port[1]<0||!make_plan(&s.plan,m)||
       !send_info(rec(m,CA_READY,0,m.a,m.b,m.c,0)))return 5;
    int ok=serve(&s);
    /* Search and watch are genuine navigations on the same origin,
     * not relabelled documents on a succession of new test ports. */
    for(unsigned i=0;ok&&is_catalog(m.c)&&i<2;i++){
        Record next;
        unsigned expected=m.c==CATALOG?RESULTS:STREAM;
        uint32_t gen=m.generation==UINT32_MAX?1:m.generation+1;
        if(!exact(&next,sizeof next,0)||!match(next,next,INIT,0)||next.a||next.b||
           next.c!=expected||next.d!=NORMAL||next.key==m.key||next.doc==m.doc||
           next.generation!=gen){ok=0;break;}
        next.a=m.a;next.b=m.b;m=next;
        s.received=0;
        ok=make_plan(&s.plan,m)&&send_info(rec(m,CA_READY,0,m.a,m.b,m.c,0))&&serve(&s);
    }
    close(s.port[0]);close(s.port[1]);SSL_CTX_free(s.ctx);
    return ok?0:6;
}
