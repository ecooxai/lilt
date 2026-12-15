#ifndef LILT_FIELDS_WIRE_H
#define LILT_FIELDS_WIRE_H
/* Local, document-only pipe. One scoped TLS request, zero resources.
 * Separate compile profiles; no proxy, account, redirect or script execution.
 * The post-HTTP values (not wire whitespace) retain their own lengths. */
#if (defined(LILT_PRIVATE_FIELDS)==defined(LILT_WATCH_FIELDS)) || defined(LILT_TEST_NETWORK) || defined(LILT_BUNDLE_FRAME) || defined(LILT_V8) || defined(LILT_TYPED_FIXTURE)
#error Isolated field inventory only
#endif
#include <glib.h>
#include <stdint.h>
#include <string.h>

enum { HELLO=0x4c465231, RESPONSE=0x4c464431, FINISH=0x4c465331, CAP=2<<20,
       DIGEST=32, FIELDS=16, FIELD_BYTES=16384 };
#define UNKNOWN_SIZE UINT32_MAX
enum { H10=10, H11=11, H2=20 };
typedef struct { uint64_t until; uint32_t tag[4]; } Lease;
typedef struct {
    Lease lease;
    uint32_t id,total,http,status,port,url,ct,cl,te,body,count,length[FIELDS],reserved;
} Envelope;
_Static_assert(sizeof(Lease)==24 && sizeof(Envelope)==136,"review envelope ABI");
enum { REVIEWED, BAD_ENVELOPE, BAD_PARSE, BAD_STRUCTURE, OVER_CAPACITY,
       UNSUPPORTED_SCRIPT, UNSUPPORTED_POLICY, NO_SCRIPTS };
typedef struct {
    uint32_t magic,status,fields,layers,meta,slots,data,inline_count,external,other;
    uint32_t unsupported_directives,js_paths,uncatalogued,non_suffix,unsupported_terms,first_failure,first_kind,first_issue;
    uint32_t compiled,required,state_bytes,known_bytes,external_bytes,assets,attempts,reserved;
} Report;
_Static_assert(sizeof(Report)==104,"review report ABI");
static inline int current_lease(const Lease *l){
    uint64_t now=(uint64_t)g_get_monotonic_time();
    return (l->tag[0]|l->tag[1]|l->tag[2]|l->tag[3])&&now<l->until&&l->until-now<=12000000u;
}
#define FIELD_DOCUMENT "/watch?v=aqz-KE-bpKQ"
#ifdef LILT_WATCH_FIELDS
#define FIELD_HOST "www.youtube.com"
static inline char *document_address(uint32_t port){
    return port==443?g_strdup("https://" FIELD_HOST FIELD_DOCUMENT):NULL;
}
#else
#define FIELD_HOST "127.0.0.1"
static inline char *document_address(uint32_t port){
    if(port<1024||port>65535)return NULL;
    return g_strdup_printf("https://" FIELD_HOST ":%u" FIELD_DOCUMENT,port);
}
#endif
static inline int plain(const char *v){
    if(!v||!*v)return 0;
    for(const unsigned char *p=(const unsigned char *)v;*p;p++)
        if((*p<32&&*p!='\t')||*p>=127)return 0;
    return 1;
}
static inline const char *skip_ws(const char *s){return s+strspn(s," \t");}
/* Exactly one media type and exactly one explicit, unambiguous charset.
 * Do not reconstruct a value from libsoup's normalized parameter table. */
static inline int exact_type(const char *v){
    if(!plain(v)||strlen(v)>128||g_ascii_strncasecmp(v,"text/html",9))return 0;
    v=skip_ws(v+9);if(*v!=';')return 0;
    v=skip_ws(v+1);if(g_ascii_strncasecmp(v,"charset",7))return 0;
    v=skip_ws(v+7);if(*v!='=')return 0;
    v=skip_ws(v+1);
    return !g_ascii_strcasecmp(v,"utf-8")||!g_ascii_strcasecmp(v,"\"utf-8\"");
}
/* Anonymous identity response only. No implicit EOF bodies on HTTP/1,
 * partial responses, trailers, competing framing or unknown coding. */
static inline int frame_type(unsigned http,const char *length,const char *coding,size_t *expected){
    *expected=0;
    if(http!=H10&&http!=H11&&http!=H2)return 0;
    if(coding)return !length&&http==H11&&!g_ascii_strcasecmp(coding,"chunked");
    if(!length)return http==H2;
    if(length[0]<'1'||length[0]>'9'||strlen(length)>7)return 0;
    for(const char *s=length;*s;s++){
        if(*s<'0'||*s>'9')return 0;
        *expected=*expected*10u+(unsigned)(*s-'0');
    }
    return *expected<=CAP;
}
static inline int checksum(const unsigned char *data,size_t length,unsigned char out[DIGEST]){
    g_autoptr(GChecksum) sha=g_checksum_new(G_CHECKSUM_SHA256);
    if(!sha)return 0;
    gsize n=DIGEST;g_checksum_update(sha,data,(gssize)length);
    g_checksum_get_digest(sha,out,&n);
    return n==DIGEST;
}
#endif
