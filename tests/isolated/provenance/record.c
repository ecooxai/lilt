/* Parsed HTTP values, length-delimited with no normalization at replay.
 * The receipt checksum protects transfer consistency. The signature binds
 * all receipts to one owner and one original transaction. */
#include "scope.h"
#include "../fields/wire.h"
_Static_assert((unsigned)CAP==(unsigned)TX_MAX&&sizeof(Lease)==sizeof(TXLease),"packet ABI");
int digest_equal(const void *data,size_t len,const unsigned char *expected){
    unsigned char sum[DIGEST];
    return checksum(data,len,sum)&&!memcmp(sum,expected,DIGEST);
}
/* Distinct owner-issued capability per resource, document and parser slot. */
void grant_token(TXLease *out,const TXLease *session,const unsigned char *docsum,
                 unsigned slot,const char *path){
    unsigned char sum[DIGEST];gsize n=DIGEST;
    g_autoptr(GChecksum) h=g_checksum_new(G_CHECKSUM_SHA256);
    g_checksum_update(h,(const unsigned char *)"UNIT",4);
    g_checksum_update(h,(const unsigned char *)session,sizeof *session);
    g_checksum_update(h,docsum,DIGEST);
    g_checksum_update(h,(const unsigned char *)&slot,4);
    g_checksum_update(h,(const unsigned char *)path,strlen(path));
    g_checksum_get_digest(h,sum,&n);
    out->expires_us=session->expires_us;
    memcpy(out->random,sum,sizeof out->random);
}
static char *field(const unsigned char **p,size_t n){
    if(!n||!g_utf8_validate((const char *)*p,n,NULL))return NULL;
    char *v=g_strndup((const char *)*p,n);
    *p+=n;
    return v;
}
void release(Record *s){
    g_free(s->url);g_free(s->body);
    for(unsigned i=0;i<TX_FIELDS;i++)g_free(s->fields[i]);
}
int decode(const unsigned char *p,unsigned n,const TXLease *token,int asset,Record *s){
    Envelope e;
    unsigned char sha[DIGEST];
    if(n<=sizeof e+DIGEST||n>CAP)return 0;
    memcpy(&e,p,sizeof e);
    if(e.id!=(asset?0x4c464131:RESPONSE)||!current_lease(&e.lease)||
       memcmp(&e.lease,token,sizeof *token)||e.total!=n||e.status!=200||
       e.port<1024||e.port>65535||e.url>160||e.ct>128||e.cl>7||e.te>7||e.reserved||
       (asset?e.count!=0:(!e.count||e.count>TX_FIELDS))||!e.body||!checksum(p,n-DIGEST,sha)||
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
    g_autofree char *expected=asset?g_strdup_printf("https://127.0.0.1:%u",e.port):document_address(e.port);
    if(!s->url||!expected)return 0;
    if(asset){
        if(!g_str_has_prefix(s->url,expected)||!test_route(s->url+strlen(expected)))return 0;
    }else if(strcmp(s->url,expected))return 0;
    g_autofree char *ct=field(&p,e.ct),*cl=field(&p,e.cl),*te=field(&p,e.te);
    size_t declared;
    if(!ct||(e.cl&&!cl)||(e.te&&!te)||
       (asset?strcmp(ct,"text/javascript; charset=utf-8")!=0:!exact_type(ct))||
       !frame_type(e.http,cl,te,&declared)||(declared&&e.body!=declared))return 0;
    for(unsigned i=0;i<e.count;i++){
        s->fields[i]=field(&p,e.length[i]);
        if(!plain(s->fields[i]))return 0;
    }
    s->body=field(&p,e.body);
    return s->body!=NULL;
}
