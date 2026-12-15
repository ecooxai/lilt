/* Measurement only. No interpreter, no acquisition broker, no display.
 * This profile consumes only the synthetic bytes sealed at build time.
 * Metadata are never interpreted as fetch or script capabilities. */
#define _GNU_SOURCE
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include "src/dom.c"
#ifdef LILT_ORDERED_ADMISSION
/* The additional profile imports the same URL resolver from its separately
 * compiled, section-pruned response parser. No interpreter is linked. */
extern const char *ordered_value(unsigned);
extern int ordered_profile(const char *,const char *);
extern int ordered_fields(char *,unsigned,char **);
extern unsigned ordered_checked(void);
extern void ordered_free(void);
#else
#include "src/url_core.h"
#endif
#include "src/program_plan.h"
ObserverResult *trial_metrics;
#include "src/scripts.c"
#include "src/classic_policy.h"
#if !defined(LILT_OFFLINE_PAIR) || !defined(LILT_NOMINATION_ONLY) || !defined(LILT_SEALED_STILL) || defined(LILT_TEST_NETWORK)
#error Disconnected projection only
#endif
#undef LILT_OFFLINE_PAIR
#define REMOTE "https://lilt.invalid"
#define ADDRESS REMOTE "/lesson"
enum { DOC=2<<20, ASSET=8<<20, TOTAL=12<<20, LIMIT=7, PROFILE=0x4e4f4d31 };
enum { OK, CLOCK, DOCUMENT, TREE, SPANS, POLICY, NO_TARGET, CAPACITY, MAPPING, FIELDS,
       CONTENT, PACKING, RECEIPT };
enum { ROLE_INLINE, ROLE_STATE, ROLE_COMMON, ROLE_OMITTED };
enum { BEFORE, ARM_A, ARM_B };
_Static_assert(PROGRAM==(4<<20)&&WIRE_NODES==256&&SCRIPT_LIMIT==96,"Review current projection limits");
typedef struct { unsigned head_len,tail_len;const char *document,*assets,*spans;unsigned sizes[LIMIT]; } Pin;
typedef struct { uint32_t slot,open,start,stop,parent,phase,role; } Span;
_Static_assert(sizeof(Span)==28,"span format");
typedef struct {Span span;Node *node;uint32_t order;char url[512];} Meta;
typedef struct {
    uint32_t status,visible,nodes,state,inline_count,ordinary,omitted,position;
    uint32_t code_a,code_b,extent_a,extent_b,matched,started;
} Summary;
typedef struct {const unsigned char *p;size_t size;} Reader;
static Document *doc;
static Meta items[SCRIPT_LIMIT];
static Summary result;
static LiltProgramPlan budget;
static uint64_t due;
#ifdef LILT_ORDERED_ADMISSION
#include "ordered_pins.h"
#define GREETING 0x4f524431u
#else
#include "nominate_pins.h"
#define GREETING PROFILE
#endif

static int fresh(void){
    uint64_t now=(uint64_t)g_get_monotonic_time()*1000;
    return now<due&&due-now<=2400000000ull;
}
static int pinned(const unsigned char *p,size_t len,const char *expected){
    g_autofree char *actual=g_compute_checksum_for_data(G_CHECKSUM_SHA256,p,len);
    return actual&&!strcmp(actual,expected);
}
static int read_words(Reader *r,uint32_t *words,size_t count){
    size_t n=count*sizeof *words;
    if(n>r->size)return 0;
    memcpy(words,r->p,n);r->p+=n;r->size-=n;return 1;
}
static char *read_text(Reader *r,unsigned n,unsigned limit){
    if(!n||n>r->size||n>limit||!g_utf8_validate((const char *)r->p,n,NULL))return NULL;
    char *p=g_strndup((const char *)r->p,n);
    r->p+=n;r->size-=n;return p;
}
/* Verify the actual wire projection rather than inferring it from the HTML
 * count. Prior to receipts, all external nodes must be descriptor-only.
 * Hash normalized wire rows and common text independently in both projections.
 * There is no authority or cross-process attestation in this comparison. */
static int project(unsigned arm,unsigned char digest[32]){
    g_autofree ScriptPage *page=g_new0(ScriptPage,1);
    g_autoptr(GArray) info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    g_autoptr(GChecksum) sum=g_checksum_new(G_CHECKSUM_SHA256);
    ProgramSet sources={.info=info};
    if(!collect_page(doc,page,&sources)||page->scripts!=result.visible||
       !page->count||page->count>WIRE_NODES||page->local_inputs||page->local_inline||
       page->capture_allowed||page->capture_all||page->mse_allowed||*page->onload||
       !wire_seal(page,FRAME_DOCUMENT,0))return 0;
    if(arm==BEFORE)result.nodes=page->count;
    if(page->count!=result.nodes)return 0;
    g_checksum_update(sum,(const unsigned char *)page->nodes,page->count*sizeof *page->nodes);
    unsigned order=0,code=0;
    for(unsigned i=0;i<page->scripts;i++){
        Meta *m=items+i;
        const ProgramInfo *s=&g_array_index(info,ProgramInfo,i);
        unsigned target=m->span.role==ROLE_OMITTED;
        unsigned blocked=(target&&arm!=ARM_B)||(arm==BEFORE&&m->span.role==ROLE_COMMON);
        unsigned kind=blocked?SCRIPT_DESCRIPTOR:m->span.role==ROLE_STATE?SCRIPT_STATE:
                      m->span.phase==1?CLASSIC_ASYNC:m->span.phase==2?CLASSIC_DEFER:CLASSIC_SYNC;
        const char *body=sources.text[i];
        if(!program_valid(s,page->count,order)||s->order!=m->order||s->kind!=kind||
           page->descriptor[i]!=blocked||!!body==blocked||s->parent>=page->count||
           g_ptr_array_index(doc->nodes,page->nodes[s->parent].index)!=m->node->parent||
           strcmp(s->url,blocked?"":m->url)||strcmp(s->source,attr(m->node,"src"))||
           strcmp(s->id,attr(m->node,"id"))||strcmp(s->type,attr(m->node,"type"))||
           strcmp(s->integrity,attr(m->node,"integrity"))||
           page->offsets[i+1]-page->offsets[i]!=(blocked?0:strlen(body)+1))return 0;
        order=s->order;
        if(!blocked&&m->span.role!=ROLE_STATE)code++;
        ProgramInfo normalized=*s;
        if(target){normalized.kind=SCRIPT_DESCRIPTOR;memset(normalized.url,0,sizeof normalized.url);}
        g_checksum_update(sum,(const unsigned char *)&m->span,sizeof m->span);
        g_checksum_update(sum,(const unsigned char *)&normalized,sizeof normalized);
        if(!target&&body)g_checksum_update(sum,(const unsigned char *)body,strlen(body)+1);
    }
    unsigned extent=page->offsets[page->scripts];
    if(arm==BEFORE)return code==result.inline_count&&extent+2*(result.ordinary+1)<=PROGRAM;
    if(extent!=budget.extent[arm==ARM_B])return 0;
    if(arm==ARM_A){result.code_a=code;result.extent_a=extent;}
    else{result.code_b=code;result.extent_b=extent;}
    gsize size=32;
    g_checksum_get_digest(sum,digest,&size);
    return size==32&&code==result.ordinary+result.inline_count+(arm==ARM_B);
}
/* The finite examples are canonical UTF-8. Check every raw attribute against
 * the parsed value before considering scripts. Never accept collapsed names. */
static unsigned attributes(const char *html,const Markup *map,const MarkPart *p,Node *node){
    if(p->self||p->after-p->start>4096||
       p->count!=(node->attr?g_hash_table_size(node->attr):0))return SPANS;
    for(unsigned j=0;j<p->count;j++){
        MarkAttr *a=map->fields+p->first+j;
        g_autofree char *name=g_strndup(html+a->start,a->key);
        const char *v=attr(node,name);
        if(!field_has(node,name)||strlen(v)!=a->length||memcmp(v,html+a->offset,a->length))return SPANS;
        if(tag(node,"script")){
            if(!among(name,"id src type nonce crossorigin integrity async defer")||
               strchr(v,'&')||strchr(v,'<')||strchr(v,'>'))return POLICY;
            if(!strcmp(name,"async")||!strcmp(name,"defer")){
                if(a->length||html[a->start+a->key]=='=')return SPANS;
            }else if(!a->offset||a->offset+a->length>=p->after||
                     html[a->offset-1]!='"'||html[a->offset+a->length]!='"')return SPANS;
        }else if(!tag(node,"meta"))return TREE;
    }
    return OK;
}
static unsigned slot(const char *html,const MarkPart *p,Node *n,unsigned order,unsigned parent,
                     const char *policy,const char *meta,unsigned *state_bytes,GChecksum *oracle){
    if(result.visible>=SCRIPT_LIMIT)return CAPACITY;
    Meta *m=items+result.visible++;
    m->node=n;m->order=order;
    m->span=(Span){result.visible,p->start,p->after,p->stop,parent,0,ROLE_INLINE};
    if(n->script||n->script_url||!n->parent||n->raw_offset!=p->after||
       n->raw_length!=p->stop-p->after||!g_str_has_prefix(html+p->stop,"</script>"))return SPANS;
    const char *nonce=attr(n,"nonce"),*type=attr(n,"type");
    int ext=field_has(n,"src"),async=field_has(n,"async"),defer=field_has(n,"defer");
    int state=state_type(type);
    if(async&&defer)return POLICY;
    if(state){
        if(ext||async||defer||!n->raw_length||field_has(n,"nonce")||
           field_has(n,"integrity")||field_has(n,"crossorigin"))return POLICY;
        if(n->raw_length>STATE_ITEM||n->raw_length>STATE_TOTAL-*state_bytes)return CAPACITY;
        *state_bytes+=n->raw_length;result.state++;
        m->span.phase=3;m->span.role=ROLE_STATE;
        n->script=g_strndup(html+p->after,n->raw_length);
    }else{
        if((*type&&!classic_mime(type))||!entry_policy(policy,nonce)||
#ifdef LILT_ORDERED_ADMISSION
           /* No directive is removed from the original document policy.
            * Compile all fields plus the earlier meta, then require both
            * independently checked source fields and the original meta.
            * The third field is guaranteed TT-only by ordered_fields. */
           !ordered_profile(nonce,meta)||!layers_allow(ordered_value(0),nonce,ext)||
           !layers_allow(ordered_value(1),nonce,ext)||
#else
           !layers_allow(policy,nonce,ext)||
#endif
           !layers_allow(meta,nonce,ext))return POLICY;
        if(!ext){
            if(async||defer||!n->raw_length||field_has(n,"crossorigin")||field_has(n,"integrity"))return POLICY;
            n->script=g_strndup(html+p->after,n->raw_length);
            if(!policy_inline(doc,CSP_SCRIPT_ELEM,n,n->script))return POLICY;
            result.inline_count++;
        }else{
            if(result.ordinary+result.omitted>=LIMIT)return CAPACITY;
            if(n->raw_length||(field_has(n,"crossorigin")&&strcmp(attr(n,"crossorigin"),"anonymous"))||
                !external_policy(policy,nonce,doc->origin.tuple)||
                !external_policy(meta,nonce,doc->origin.tuple))return POLICY;
            if(!narrow_path(attr(n,"src"),m->url))return NO_TARGET;
            for(unsigned j=0;j+1<result.visible;j++)if(!strcmp(items[j].url,m->url))return NO_TARGET;
            m->span.phase=async?1:defer?2:0;
            unsigned reason=0;
            g_autofree char *baseline=entry_source(doc,n,policy,&reason);
            if(!baseline){
                if(reason!=OMIT_EXT||g_str_has_suffix(m->url,".js")||result.omitted++)return NO_TARGET;
                m->span.role=ROLE_OMITTED;result.position=result.visible;
            }else{
                if(reason||strcmp(baseline,m->url))return NO_TARGET;
                m->span.role=ROLE_COMMON;result.ordinary++;
            }
        }
    }
    g_checksum_update(oracle,(const unsigned char *)&m->span,sizeof m->span);
    return OK;
}
static unsigned walk(const Markup *map,const char *html,const char *policy,const Pin *pin){
    if(!doc||!doc->policy||doc->policy_incomplete||doc->truncated||!doc->body||
       !doc->origin.document_id||!origin_allows(&doc->origin,ADDRESS)||strcmp(doc->base,ADDRESS))return TREE;
    g_autoptr(GChecksum) oracle=g_checksum_new(G_CHECKSUM_SHA256);
    g_autofree Node **resolved=g_new0(Node *,map->h.parts+4);
    resolved[2]=g_ptr_array_index(doc->nodes,2);resolved[3]=doc->body;
    const char *meta=NULL;
    unsigned index=4,state_bytes=0;
    for(unsigned i=0;i<map->h.parts;i++){
        const MarkPart *p=map->parts+i;
        if(p->type==M_TEXT&&p->parent!=UINT32_MAX)return TREE;
        if(p->type!=M_START)continue;
        if(p->parent==UINT32_MAX){if(p->count)return TREE;continue;}
        if(index>=doc->nodes->len||p->parent<2||p->parent>=4+i)return TREE;
        Node *n=g_ptr_array_index(doc->nodes,index++);
        if(resolved[p->parent]!=n->parent||!n->parent||template_content(n)||
           !among(n->name,"script meta main article section i")||
           strlen(n->name)!=p->name_len||memcmp(n->name,html+p->start+1,p->name_len))return TREE;
        resolved[i+4]=n;
        unsigned rc=attributes(html,map,p,n);if(rc)return rc;
        if(tag(n,"meta")){
            if(meta||result.visible||p->parent!=2||p->count!=2||
               strcmp(attr(n,"http-equiv"),"Content-Security-Policy"))return TREE;
            meta=attr(n,"content");
            if(!*meta||strpbrk(meta,"<>\"&,")||!classic_policy(meta))return POLICY;
        }else if(tag(n,"script")){
            if(!meta)return TREE;
            unsigned owner=p->parent<4?p->parent:map->parts[p->parent-4].start;
            rc=slot(html,p,n,index,owner,policy,meta,&state_bytes,oracle);
            if(rc)return rc;
        }
    }
    if(index!=doc->nodes->len)return TREE;
    if(!result.ordinary||result.omitted!=1)return NO_TARGET;
    if(strcmp(g_checksum_get_string(oracle),pin->spans))return SPANS;
    /* The fixed case supplies lengths, not code or a fetched capability.
     * Do not open the second pipe phase if either plan cannot fit. */
    unsigned record=0;
    for(unsigned i=0;i<result.visible;i++){
        const Span *q=&items[i].span;
        size_t n=q->role>=ROLE_COMMON?pin->sizes[record++]:q->stop-q->start;
        if(!plan_script(&budget,n,q->role==ROLE_STATE,q->role==ROLE_OMITTED))return CAPACITY;
    }
    if(record!=result.ordinary+1||budget.state_bytes!=state_bytes)return CAPACITY;
    doc->viewport_w=800;doc->viewport_h=600;
    return project(BEFORE,NULL)?OK:CAPACITY;
}
static unsigned nominate(const unsigned char *p,const Pin *pin){
    (void)inline_source;(void)classic_document;
    Reader r={p,pin->head_len};
    uint32_t lengths[2];
    if(!read_words(&r,lengths,2)||pin->head_len>DOC)return DOCUMENT;
    g_autofree char *raw=read_text(&r,lengths[0],4096);
    g_autofree char *html=read_text(&r,lengths[1],DOC);
    g_autofree char *policy=NULL;
#ifdef LILT_ORDERED_ADMISSION
    if(r.size||!html||!raw||!ordered_fields(raw,lengths[1],&policy))return DOCUMENT;
#else
    if(r.size||!html||!raw||!field_snapshot(raw,1,lengths[1],&policy,NULL))return DOCUMENT;
#endif
    if(!entry_policy(policy,NULL))return POLICY;
    doc=parse_mode(ADDRESS,html,lengths[1],FALSE,policy,FALSE,NULL,NULL);
    Markup map={0};unsigned rc=TREE;
    if(mark_parse(html,lengths[1],&map)&&validate_markup(&map,html,lengths[1])&&!map.h.flags)
        rc=walk(&map,html,policy,pin);
    markup_free(&map);return rc;
}
static unsigned receive_records(const unsigned char *data,const Pin *pin){
    Reader r={data,pin->tail_len};
    Meta *target=NULL;
    g_autoptr(GBytes) grant=NULL;
    const char *type=NULL;
    for(unsigned i=0;i<result.visible;i++){
        Meta *m=items+i;
        if(m->span.role<ROLE_COMMON)continue;
        uint32_t w[6];
        if(!read_words(&r,w,6)||w[0]!=i+1||w[1]!=m->span.phase||w[2]!=200||w[5]!=budget.length[i])return MAPPING;
        g_autofree char *url=read_text(&r,w[3],511);
        if(!url||strcmp(url,m->url))return MAPPING;
        g_autofree char *raw=read_text(&r,w[4],4096);
        const char *mime=NULL;
        if(!raw||!field_snapshot(raw,0,w[5],NULL,&mime))return FIELDS;
        if(!w[5]||w[5]>ASSET||w[5]>r.size||
            !g_utf8_validate((const char *)r.p,w[5],NULL))return CONTENT;
        g_autoptr(GBytes) bytes=g_bytes_new_static(r.p,w[5]);
        r.p+=w[5];r.size-=w[5];
        Response check={.url=url,.mime=(char *)mime,.status=200,.body=bytes};
        if(m->span.role==ROLE_OMITTED){
            if(target||(field_has(m->node,"integrity")&&!integrity_matches(attr(m->node,"integrity"),bytes)))return CONTENT;
            target=m;grant=g_bytes_ref(bytes);type=mime;
        }else if(!classic_source(doc,m->node,&check,ASSET+1))return CONTENT;
    }
    if(!target||r.size)return MAPPING;
    unsigned char a[32],b[32];
    if(target->node->script||target->node->script_url||!project(ARM_A,a))return PACKING;
    Response candidate={.url=target->url,.mime=(char *)type,.body=grant,.status=200};
    if(!classic_source(doc,target->node,&candidate,ASSET+1))return CONTENT;
    if(!project(ARM_B,b)||memcmp(a,b,32)||result.code_a+1!=result.code_b||
       result.extent_a+g_bytes_get_size(grant)+1!=result.extent_b)return PACKING;
    result.matched=1;
    return OK;
}
/* The finite index pins the exact head and designated tail together. Wait
 * at the phase boundary: no resource byte is read before full nomination.
 * Rejected heads have no continuation. No host input selects a URL. */
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 3;
    uint32_t hello[]={GREETING,SCRIPT_LIMIT,PROGRAM,sizeof result};
    uint32_t ordinal;
    if(transfer(hello,sizeof hello,1)||transfer(&ordinal,sizeof ordinal,0)||
       ordinal>=G_N_ELEMENTS(pins)||transfer(&due,sizeof due,0))return 4;
    const Pin *pin=pins+ordinal;
    if(!pin->head_len||pin->head_len>DOC+1||!pin->tail_len||pin->tail_len>TOTAL-pin->head_len)return 5;
    if(pin->head_len>DOC||!fresh()){
        result.status=pin->head_len>DOC?DOCUMENT:CLOCK;
        return transfer(&result,sizeof result,1)?6:0;
    }
    g_autofree unsigned char *p=g_malloc(pin->head_len);
    if(transfer(p,pin->head_len,0)||!pinned(p,pin->head_len,pin->document))return 6;
    result.status=fresh()?nominate(p,pin):CLOCK;
    if(!fresh())result.status=CLOCK;
    if(transfer(&result,sizeof result,1))return 7;
    if(!result.status){
#ifdef LILT_ORDERED_ADMISSION
        /* Emit the real original ordinal, role and phase for each slot,
         * not a rank among attempted scripts or a body-derived estimate. */
        uint32_t proof[6+SCRIPT_LIMIT]={ordered_checked(),budget.slots,budget.state_bytes,
                                       budget.extent[0],budget.extent[1],result.position};
        for(unsigned i=0;i<result.visible;i++){
            const Span *m=&items[i].span;
            proof[6+i]=(m->slot<<8)|(m->role<<4)|m->phase;
        }
        if(!fresh()||transfer(proof,sizeof proof,1))return 11;
#endif
        g_autofree unsigned char *payload=g_malloc(pin->tail_len);
        uint32_t receipt;
        unsigned char extra;
        if(transfer(&receipt,sizeof receipt,0)||transfer(payload,pin->tail_len,0)||
           read(0,&extra,1)!=0||!pinned(payload,pin->tail_len,pin->assets))return 8;
        result.status=receipt==ordinal?receive_records(payload,pin):RECEIPT;
        if(!fresh())return 9;
        if(transfer(&result,sizeof result,1))return 10;
    }
#ifdef LILT_ORDERED_ADMISSION
    ordered_free();
#endif
    free_document(doc);
    return 0;
}
