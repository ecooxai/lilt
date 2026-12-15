/* Two distinct programs. Inspection has no interpreter. The second image
 * cannot accept a partial or mixed set of responses. Neither can acquire. */
#define _GNU_SOURCE
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include "src/dom.c"
#ifdef LILT_NO_PROGRAM
#include "src/url_core.h"
#endif
static ObserverResult metrics;
ObserverResult *trial_metrics=&metrics;
#include "src/scripts.c"
#include "src/program_plan.h"
#include "src/classic_policy.h"
#include "src/typed_policy.h"
#include "scope.h"
#if !defined(LILT_SEALED_STILL) || !defined(LILT_TYPED_FIXTURE) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER) || defined(LILT_BUNDLE_FRAME)
#error No network, public, V8 or widened-bundle profile
#endif
_Static_assert(PROGRAM==4194304&&SCRIPT_LIMIT==96&&WIRE_NODES==256,"program budgets");
TTProfile tt_profile;
static Document *document;
static Challenge challenge;
#include "map.h"
#ifdef LILT_NO_PROGRAM
static int review(void){
    uint32_t n;
    if(transfer(&n,sizeof n,0)||!n||n>TX_MAX)return 5;
    g_autofree unsigned char *raw=g_malloc(n);
    unsigned char extra;
    if(transfer(raw,n,0)||read(0,&extra,1)||!live_challenge(&challenge))return 6;
    Record page={0};
    catalog.status=decode(raw,n,&challenge.txn,0,&page)?preflight(&page):TX_RECEIPT;
    release(&page);
    if(catalog.status){
        unsigned first=catalog.first,code=catalog.status;
        memset(&catalog,0,sizeof catalog);
        catalog.status=code;catalog.first=first;
    }
    return !live_challenge(&challenge)||transfer(&catalog,sizeof catalog,1)?7:0;
}
#else
#ifndef LILT_BOOTSTRAP_SESSION
#error Private, role-bound offline actions only
#endif
extern int crypto_sign_verify_detached(const unsigned char *,const unsigned char *,
                                       unsigned long long,const unsigned char *);
static Assignment assignment;
static Record records[TX_LIMIT+1];
Result state;
#include "action.h"
static unsigned accepted(const unsigned char *signature){
    if(crypto_sign_verify_detached(signature,(const unsigned char *)&assignment,
          sizeof assignment,challenge.owner)||memcmp(&challenge,&assignment.challenge,sizeof challenge)||
          assignment.magic!=TX_MAGIC||assignment.reserved||assignment.mode>1||
          assignment.count<2||assignment.count>TX_LIMIT+1||assignment.total>TX_TOTAL||
          assignment.port<1024||assignment.port>65535)return TX_PROOF;
    unsigned bytes=0,last=0;
    for(unsigned i=0;i<=TX_LIMIT;i++){
        const Part *p=assignment.part+i;
        if(i>=assignment.count){
            if(memcmp(p,&(Part){0},sizeof *p))return TX_PROOF;
        }else{
            if(p->size<=168||p->size>TX_MAX||p->slot>TX_ROWS||
               (!i?p->slot!=0:p->slot<=last))return TX_PROOF;
            bytes+=p->size;last=p->slot;
        }
    }
    return bytes==assignment.total?TX_OK:TX_PROOF;
}
static unsigned admit(unsigned char *input){
    uint32_t offset=0;
    Record *page=records;
    for(unsigned i=0;i<assignment.count;i++){
        const Part *part=assignment.part+i;
        if(!digest_equal(input+offset,part->size,part->digest))return TX_RECEIPT;
        offset+=part->size;
    }
    if(offset!=assignment.total||!decode(input,assignment.part[0].size,&challenge.txn,0,page)||
       page->port!=assignment.port)return TX_RECEIPT;
    unsigned status=preflight(page);
    if(status){state.first=catalog.first;return status;}
    if(catalog.assets+1!=assignment.count||
       !digest_equal(&catalog,sizeof catalog,assignment.map))return TX_MAPPING;
    state.slots=catalog.slots;
    /* Size the whole original program before any JavaScript can run. */
    LiltProgramPlan plan={0};
    unsigned item=0;
    offset=assignment.part[0].size;
    for(unsigned i=0;i<catalog.slots;i++){
        Original row=catalog.map[i];
        size_t length=row.stop-row.after;
        state.first=i+1;
        if(row.role>=SLOT_UNIT){
            if(item+1>=assignment.count)return TX_MAPPING;
            item++;
            const Part *part=assignment.part+item;
            if(part->slot!=row.slot)return TX_MAPPING;
            Record *asset=records+item;
            const char *path=attr(program[i],"src");
            TXLease grant;
            grant_token(&grant,&challenge.txn,assignment.part[0].digest,row.slot,path);
            g_autofree char *target=resolve_url(document->base,path);
            if(!decode(input+offset,part->size,&grant,1,asset)||
               assignment.port!=asset->port||g_strcmp0(target,asset->url))return TX_RECEIPT;
            offset+=part->size;
            length=asset->size;
        }
        if(!plan_script(&plan,length,row.role==SLOT_DATA,0))return TX_BUDGET;
    }
    if(offset!=assignment.total||item!=catalog.assets)return TX_MAPPING;
    state.program=plan.extent[0];
    for(unsigned i=1;i<assignment.count;i++){
        unsigned j=assignment.part[i].slot-1;
        state.first=j+1;
        Record *s=records+i;
        g_autoptr(GBytes) body=g_bytes_new_static(s->body,s->size);
        Response r={.status=200,.mime="text/javascript",.url=s->url,.body=body};
        if(!classic_source(document,program[j],&r,plan.length[j]+1))return TX_INTEGRITY;
    }
    state.first=0;
    if(!live_challenge(&challenge))return TX_LEASE;
    return launch(&plan);
}
static int boot(void){
    unsigned char sig[TX_SIGNATURE],more;
    if(transfer(sig,sizeof sig,0)||transfer(&assignment,sizeof assignment,0))return 5;
    state.code=accepted(sig);
    if(!state.code){
        g_autofree unsigned char *raw=g_malloc(assignment.total);
        if(transfer(raw,assignment.total,0)||read(0,&more,1)||!live_challenge(&challenge))return 6;
        state.code=admit(raw);
    }else if(read(0,&more,1))return 6;
    for(unsigned i=0;i<=TX_LIMIT;i++)release(records+i);
    return !live_challenge(&challenge)||transfer(&state,sizeof state,1)?7:0;
}
#endif
int main(int argc,char **argv){
    (void)argv;(void)classic_document;(void)inline_source;(void)classic_source;
    if(argc!=1||!restricted())return 3;
#ifdef LILT_NO_PROGRAM
    uint32_t hello[]={TX_MAGIC,TX_PROGRAM,TX_MAX,sizeof catalog};
#else
    uint32_t hello[]={TX_MAGIC,TX_PROGRAM,TX_TOTAL,sizeof state};
#endif
    if(transfer(hello,sizeof hello,1)||transfer(&challenge,sizeof challenge,0)||
       !live_challenge(&challenge))return 4;
    /* Hold the owner key and lifetime before taking any page bytes. */
    uint32_t ready=TX_MAGIC+1;
    if(transfer(&ready,sizeof ready,1))return 4;
#ifdef LILT_NO_PROGRAM
    int code=review();
#else
    int code=boot();
#endif
    if(document)free_document(document);
    return code;
}
