/* No loader, UI, media output, CLI inputs or browser profile. Exchange
 * consent only with the owner of the pre-verified pipes. The signing key
 * used for the finite authored fixture set never enters this image. */
#define _GNU_SOURCE
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include <sys/random.h>
#include <glib.h>
#include "wire.h"
#include "pair_verifier.h"
extern int crypto_sign_verify_detached(const unsigned char *,const unsigned char *,
                                       unsigned long long,const unsigned char *);
extern int sodium_memcmp(const void *,const void *,size_t);
extern void sodium_memzero(void *,size_t);

static int fresh(const Grant *g){
    uint64_t now=(uint64_t)g_get_monotonic_time()*1000;
    return g->due_ns>now && g->due_ns-now<=2500000000ull;
}
static int proof(const Grant *g,const char *domain,const void *p,size_t size,unsigned char out[32]){
    GHmac *h=g_hmac_new(G_CHECKSUM_SHA256,g->key,sizeof g->key);
    if(!h)return 0;
    g_hmac_update(h,(const guchar *)domain,strlen(domain));
    g_hmac_update(h,(const guchar *)g,offsetof(Grant,mac));
    g_hmac_update(h,p,size);
    gsize length=32;g_hmac_get_digest(h,out,&length);g_hmac_unref(h);
    return length==32;
}
static int receive(const Hello *hello,Grant *g){
    unsigned char tag[32],extra;
    if(transfer(g,sizeof *g,0)||g->magic!=ARM||!fresh(g)||
       (g->role!=1&&g->role!=2)||!g->example||g->example>127||
       !g->bytes||g->bytes>MAX_PACKET||memcmp(g->challenge,hello->challenge,16))return 3;
    g_autofree unsigned char *packet=g_try_malloc(g->bytes);
    if(!packet||transfer(packet,g->bytes,0)||!fresh(g)||
       !proof(g,"CLAIM",packet,g->bytes,tag)||sodium_memcmp(tag,g->mac,32)||
       crypto_sign_verify_detached(g->signature,packet,g->bytes,verifier))return 3;
    Prepared ready={0};
#ifdef LILT_PAIR_ADMISSION
    if(!pair_plan(g,packet,&ready))return (int)stop_stage;
    if(!fresh(g)||
#else
    if(!pair_plan(g,packet,&ready)||!fresh(g)||
#endif
       !proof(g,"READY",&ready,offsetof(Prepared,mac),ready.mac))return 3;
    if(transfer(&ready,sizeof ready,1))return 4;
    /* Parent must hold two valid acknowledgments before issuing this
     * role/session-specific proof. No queued code, no VM before this point. */
    unsigned char go[32];
    if(transfer(go,sizeof go,0)||read(0,&extra,1)!=0||!fresh(g)||
       !proof(g,"GO",&ready,sizeof ready,tag)||sodium_memcmp(tag,go,32))return 4;
    Outcome result={0};
    if(!pair_dispatch(&result)||!fresh(g)||
       !proof(g,"DONE",&result,offsetof(Outcome,mac),result.mac))return 5;
    return transfer(&result,sizeof result,1)?5:0;
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 9;
    Hello hello={.magic=HELLO,.version=VERSION,.limit=MAX_PACKET,.slots=MAX_SLOTS};
    if(getrandom(hello.challenge,sizeof hello.challenge,0)!=(ssize_t)sizeof hello.challenge||
       transfer(&hello,sizeof hello,1))return 9;
    Grant g={0};
    int status=receive(&hello,&g);
    sodium_memzero(&g,sizeof g);
    pair_teardown();
    return status;
}
