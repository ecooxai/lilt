/* Consumer of the ordinary private TLS response format. The digest protects
 * transfer consistency. The transport supervisor authenticates the origin,
 * while the compiled byte commitments restrict this test to authored inputs. */
#include "types.h"
#include "../fields/wire.h"
#include "fixture.h"
_Static_assert((unsigned)CAP==(unsigned)PRIVATE_CAP && sizeof(Lease)==sizeof(Token),"envelope");
static char *field(const unsigned char **p,size_t n){
    if(!n||!g_utf8_validate((const char *)*p,n,NULL))return NULL;
    char *v=g_strndup((const char *)*p,n);
    *p+=n;
    return v;
}
static int hash(const Source *s,const char *expected){
    g_autofree char *actual=g_compute_checksum_for_data(G_CHECKSUM_SHA256,(const guchar *)s->text,s->size);
    return actual&&!strcmp(actual,expected);
}
int pinned(const Source *doc,const Source *script){
    if(doc->port!=script->port||!hash(script,unit_pin))return 0;
    if(doc->count==1){
        g_autofree char *group=g_strjoin(", ",policy_pin[0],policy_pin[1],policy_pin[2],NULL);
        if(g_strcmp0(group,doc->fields[0]))return 0;
    }else if(doc->count==POLICY_COUNT){
        for(unsigned i=0;i<POLICY_COUNT;i++)if(g_strcmp0(doc->fields[i],policy_pin[i]))return 0;
    }else return 0;
    for(unsigned i=0;i<G_N_ELEMENTS(markup_pin);i++)if(hash(doc,markup_pin[i]))return 1;
    return 0;
}
void release_source(Source *s){
    g_free(s->url);g_free(s->text);
    for(unsigned i=0;i<POLICY_COUNT;i++)g_free(s->fields[i]);
}
int decode_receipt(const unsigned char *p,size_t n,const Token *token,int asset,Source *s){
    Envelope e;
    unsigned char sha[DIGEST];
    if(n<=sizeof e+DIGEST||n>CAP)return 0;
    memcpy(&e,p,sizeof e);
    if(e.id!=(asset?0x4c464131:RESPONSE)||!current_lease(&e.lease)||
       memcmp(&e.lease,token,sizeof *token)||e.total!=n||e.status!=200||
       e.port<1024||e.port>65535||e.url>160||e.ct>128||e.cl>7||e.te>7||e.reserved||
       (asset?e.count!=0:(e.count!=1&&e.count!=POLICY_COUNT))||!e.body||!checksum(p,n-DIGEST,sha)||
       memcmp(sha,p+n-DIGEST,DIGEST))return 0;
    uint64_t total=sizeof e+DIGEST+e.url+e.ct+e.cl+e.te+e.body;
    for(unsigned i=0;i<FIELDS;i++){
        if((i<e.count)!=!!e.length[i]||e.length[i]>FIELD_BYTES)return 0;
        total+=e.length[i];
    }
    if(total!=n)return 0;
    p+=sizeof e;
    s->url=field(&p,e.url);
    s->size=e.body;s->port=e.port;s->count=e.count;
    g_autofree char *expected=asset?g_strdup_printf("https://127.0.0.1:%u/controller.js",e.port):
                                      document_address(e.port);
    g_autofree char *ct=field(&p,e.ct),*cl=field(&p,e.cl),*te=field(&p,e.te);
    size_t declared;
    if(!s->url||strcmp(s->url,expected)||!ct||(e.cl&&!cl)||(e.te&&!te)||
       (asset?strcmp(ct,"text/javascript; charset=utf-8")!=0:!exact_type(ct))||
       !frame_type(e.http,cl,te,&declared)||(declared&&e.body!=declared))return 0;
    for(unsigned i=0;i<e.count;i++){
        s->fields[i]=field(&p,e.length[i]);
        if(!plain(s->fields[i]))return 0;
    }
    s->text=field(&p,e.body);
    return s->text!=NULL;
}
