/* One immutable mixed-script document. This process neither acquires bytes
 * nor represents a client: only the finite locally signed corpus is valid. */
#define _GNU_SOURCE
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include "src/dom.c"
static ObserverResult metrics;
ObserverResult *trial_metrics=&metrics;
#include "src/scripts.c"
#include "src/typed_policy.h"
#include "src/program_plan.h"
#include "src/classic_policy.h"
#include "lesson_key.h"
#if !defined(LILT_SEALED_STILL) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER) || !defined(LILT_OFFLINE_SURFACE)
#error Only the offline, disconnected synthetic C control
#endif
extern int crypto_sign_verify_detached(const unsigned char *,const unsigned char *,
                                       unsigned long long,const unsigned char *);
#define ADDRESS "https://lilt.invalid/lesson"
#define ASSET_URL "https://lilt.invalid/unit.js"
enum { PROFILE=0x54544f31, ENVELOPE=32768, SLOTS=4, FIELD_COUNT=3, META_BYTES=4096 };
enum { READY, SIGNATURE, ENVELOPE_ERROR, FIELDS, POLICY, MAP, SIZE, PAYLOAD, INTEGRITY,
       PACKING, REALM, COMMIT };
_Static_assert(PROGRAM==4194304 && SCRIPT_LIMIT==96 && WIRE_NODES==256,"profile changed");
typedef struct { uint32_t slot,begin,start,stop,kind; } Range;
typedef struct {
    uint32_t magic,ordinal,header,html,resource,target,status,reply,size,slots;
    Range map[SLOTS];
    unsigned char sha[32];
} Receipt;
_Static_assert(sizeof(Receipt)==152,"format");
typedef struct {
    uint32_t stop,fields,layers,required,lists,slots,packed,asset,attempted,faults,verified,shape;
} Result;
typedef struct {
    const unsigned char *cursor;
    size_t left;
} Slice;
static uint64_t due;
TTProfile tt_profile;
static LiltProgramPlan plan;
static Receipt grant;
static Result result;
static Document *doc;
static Node *items[SLOTS],*view,*marker;
static unsigned row[SLOTS];

static int fresh(void){
    uint64_t now=(uint64_t)g_get_monotonic_time()*1000;
    return due>now && due-now<=2400000000ull;
}
static char *text_field(Slice *s,uint32_t size,uint32_t limit){
    if(!size||size>limit||size>s->left||!g_utf8_validate((const char *)s->cursor,size,NULL))return NULL;
    char *p=g_strndup((const char *)s->cursor,size);
    s->cursor+=size;s->left-=size;
    return p;
}
/* Model only an unambiguous, canonical fixture response. The compiler sees
 * the separate original values. Do not normalize duplicates or Report-Only
 * into a grant, or use joined fields to discover header boundaries. */
static int headers(char *buf,unsigned size,const char **values){
    const char *key="Content-Security-Policy: ";
    const char *mime=values?"text/html":"text/javascript";
    g_autofree char *preamble=g_strdup_printf(
        "Content-Type: %s; charset=UTF-8\r\nContent-Length: %u\r\n",mime,size);
    if(!g_str_has_prefix(buf,preamble))return 0;
    char *q=buf+strlen(preamble);
    if(values){
        for(unsigned i=0;i<FIELD_COUNT;i++){
            if(!g_str_has_prefix(q,key))return 0;
            q+=strlen(key);
            char *end=strstr(q,"\r\n");
            if(!end||end==q)return 0;
            *end=0;
            if(strpbrk(q,"\r\n"))return 0;
            values[i]=q;q=end+2;
        }
    }
    return !strcmp(q,"\r\n");
}
static int leaf(const Node *n,const char *expect){
    return n&&n->first&&n->first==n->last&&tag(n->first,"#text")&&
           !g_strcmp0(n->first->text,expect);
}
/* Compare the signed raw spans with the actual parsed tree. All executable
 * slots, including the independently supplied source, must be parser-bound
 * and authorized by every applicable source layer before accepting it. */
static int inspect(const char *html,const char *const *fields){
    static const char *const id[]={"start","seed","unit","finish"};
    static const unsigned nattrs[]={2,2,4,2};
    if(!doc||!doc->policy||doc->truncated||doc->policy_incomplete||!doc->body||
       !doc->origin.document_id||strcmp(doc->url,ADDRESS)||strcmp(doc->base,ADDRESS)||
       !origin_allows(&doc->origin,ASSET_URL)||strcmp(doc->title,"Initial"))return MAP;
    unsigned next=0,last=0;
    for(unsigned i=0;i<doc->nodes->len;i++){
        Node *n=g_ptr_array_index(doc->nodes,i);
        if(tag(n,"base")||tag(n,"meta")||tag(n,"template")||template_content(n))return MAP;
        if(!strcmp(attr(n,"id"),"view"))view=n;
        if(!strcmp(attr(n,"id"),"marker"))marker=n;
        if(!tag(n,"script"))continue;
        if(next==SLOTS||n->script||n->script_url||!n->parent)return MAP;
        unsigned k=next++;
        const Range *r=grant.map+k;
        if(r->slot!=k+1||r->kind!=(k==1?1u:k==2?2u:0u)||r->begin<last||
           r->start<=r->begin+8ull||r->stop<r->start||r->stop+9ull>grant.html||
           memcmp(html+r->begin,"<script ",8)||html[r->start-1]!='>'||
           memcmp(html+r->stop,"</script>",9)||n->raw_offset!=r->start||
           n->raw_length!=r->stop-r->start||strcmp(attr(n,"id"),id[k])||
           !n->attr||g_hash_table_size(n->attr)!=nattrs[k])return MAP;
        last=r->stop+9;
        if(k==1||k==2){
            if(!tag(n->parent,"section")||n->parent->parent!=doc->body||
               (k==2&&n->parent!=items[1]->parent))return MAP;
        }else if(n->parent!=doc->body)return MAP;
        items[k]=n;row[k]=i+1;
        if(!plan_script(&plan,k==2?grant.size:n->raw_length,k==1,0))return SIZE;
        if(k==1){
            if(strcmp(attr(n,"type"),"application/json"))return MAP;
            n->script=g_strndup(html+r->start,n->raw_length);
            continue;
        }
        TTProfile profile;
        if(!tt_compile(&profile,fields,FIELD_COUNT,attr(n,"nonce"))||
           !profile.required||!profile.lists||profile.layers!=FIELD_COUNT)return POLICY;
        if(!k)tt_profile=profile;
        else if(memcmp(&profile,&tt_profile,sizeof profile))return POLICY;
        if(k==2){
            if(n->raw_length||strcmp(attr(n,"src"),"/unit.js")||!*attr(n,"integrity"))return MAP;
            g_autofree char *absolute=resolve_url(doc->base,attr(n,"src"));
            if(!absolute||strcmp(absolute,ASSET_URL))return MAP;
        }else{
            n->script=g_strndup(html+r->start,n->raw_length);
            if(!policy_inline(doc,CSP_SCRIPT_ELEM,n,n->script))return POLICY;
        }
    }
    if(next!=SLOTS||plan.slots!=SLOTS||plan.extent[0]!=plan.extent[1]||
       !leaf(view,"Before")||!leaf(marker,"Waiting"))return MAP;
    result=(Result){.fields=FIELD_COUNT,.layers=tt_profile.layers,.required=tt_profile.required,
        .lists=tt_profile.lists,.slots=plan.slots,.packed=plan.extent[0],.asset=grant.size};
    doc->viewport_w=800;doc->viewport_h=600;
    return READY;
}
static unsigned prepare(const unsigned char *buf,uint32_t count,uint32_t ordinal){
    if(count<sizeof grant)return ENVELOPE_ERROR;
    memcpy(&grant,buf,sizeof grant);
    if(grant.magic!=PROFILE||grant.ordinal!=ordinal||ordinal>=CASES||
       grant.slots!=SLOTS||grant.status!=200||grant.reply!=200||!grant.size)return FIELDS;
    Slice s={buf+sizeof grant,count-sizeof grant};
    g_autofree char *head=text_field(&s,grant.header,META_BYTES);
    g_autofree char *html=text_field(&s,grant.html,ENVELOPE);
    g_autofree char *asset=text_field(&s,grant.resource,META_BYTES);
    g_autofree char *target=text_field(&s,grant.target,128);
    const char *fields[FIELD_COUNT+1]={0};
    if(!head||!html||!asset||!target||s.left||strcmp(target,ASSET_URL)||
       !headers(head,grant.html,fields)||!headers(asset,grant.size,NULL))return FIELDS;
    g_autofree char *all=g_strjoinv(",",(char **)fields);
    doc=parse_mode(ADDRESS,html,grant.html,FALSE,all,FALSE,NULL,NULL);
    return inspect(html,fields);
}
/* No typed policy is installed into the interpreter until the payload
 * matches the signed record, the original resource policy, and wire plan. */
static unsigned complete(const unsigned char *payload){
    g_autoptr(GChecksum) sha=g_checksum_new(G_CHECKSUM_SHA256);
    unsigned char got[32];gsize n=32;
    g_checksum_update(sha,payload,grant.size);g_checksum_get_digest(sha,got,&n);
    if(n!=32||memcmp(got,grant.sha,32)||!g_utf8_validate((const char *)payload,grant.size,NULL))return PAYLOAD;
    g_autoptr(GBytes) bytes=g_bytes_new_static(payload,grant.size);
    Response res={.url=ASSET_URL,.mime="text/javascript",.status=200,.body=bytes};
    if(!classic_source(doc,items[2],&res,plan.length[2]+1))return INTEGRITY;
    g_autofree ScriptPage *in=g_new0(ScriptPage,1);
    g_autoptr(GArray) info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=info};
    if(!collect_page(doc,in,&set)||in->scripts!=SLOTS||info->len!=SLOTS||
       !in->count||in->count>WIRE_NODES||in->offsets[SLOTS]!=plan.extent[0]||
       *in->onload||in->local_inline||in->local_inputs||in->capture_allowed||
       in->capture_all||in->mse_allowed||in->progressive||!wire_seal(in,FRAME_DOCUMENT,0))return PACKING;
    Node *nodes[NODES]={0};
    for(unsigned i=0;i<in->count;i++)nodes[i]=g_ptr_array_index(doc->nodes,in->nodes[i].index);
    for(unsigned i=0;i<SLOTS;i++){
        const ProgramInfo *s=&g_array_index(info,ProgramInfo,i);
        if(!program_valid(s,in->count,i?row[i-1]:0)||s->order!=row[i]||
           s->kind!=(i==1?SCRIPT_STATE:CLASSIC_SYNC)||s->parent>=in->count||
           nodes[s->parent]!=items[i]->parent||strcmp(s->id,attr(items[i],"id"))||
           strcmp(s->type,attr(items[i],"type"))||strcmp(s->source,attr(items[i],"src"))||
           strcmp(s->integrity,attr(items[i],"integrity"))||strcmp(s->url,i==2?ASSET_URL:"")||
           in->offsets[i+1]-in->offsets[i]!=plan.length[i]+1||set.text[i]!=items[i]->script)return PACKING;
    }
    if(!fresh())return REALM;
    ScriptPage *out=NULL;
    int ok=run_realm(in,(ProgramInfo *)info->data,set.text,&out);
    result.attempted=metrics.attempted;result.faults=ok&&out?out->faults:0;
    if(!ok||!out||!fresh()||!wire_identify(out,FRAME_INITIAL,in->document_id,0)||
       out->media_action||out->media_seek_us||out->clip.bytes||out->audio.bytes)return REALM;
    if(!apply_page(doc,in,out,nodes,NULL,NULL))return COMMIT;
    result.verified=!strcmp(doc->title,"Verified")&&marker->parent==doc->body&&leaf(marker,"Finished");
    if(view->parent!=doc->body)return COMMIT;
    if(leaf(view,"Before"))result.shape=1;
    else if(view->first&&view->first==view->last&&tag(view->first,"span")&&leaf(view->first,"After"))
        result.shape=2;
    return READY;
}
int main(int argc,char **argv){
    (void)argv;(void)classic_document;(void)inline_source;
    if(argc!=1||!restricted())return 3;
    uint32_t hello[]={PROFILE,PROGRAM,ENVELOPE,sizeof(Result)}, request[2];
    if(transfer(hello,sizeof hello,1)||transfer(&due,sizeof due,0)||!fresh()||
       transfer(request,sizeof request,0)||request[0]>=CASES||!request[1]||request[1]>ENVELOPE)return 4;
    unsigned char sig[64];
    g_autofree unsigned char *raw=g_malloc(request[1]);
    if(transfer(sig,sizeof sig,0)||transfer(raw,request[1],0)||!fresh())return 5;
    result.stop=crypto_sign_verify_detached(sig,raw,request[1],verifier)?
        SIGNATURE:prepare(raw,request[1],request[0]);
    if(!fresh()||transfer(&result,sizeof result,1))return 6;
    if(result.stop==READY){
        g_autofree unsigned char *code=g_malloc(grant.size);
        unsigned char extra;
        if(transfer(code,grant.size,0)||read(0,&extra,1)!=0||!fresh())return 7;
        result.stop=complete(code);
        if(!fresh()||transfer(&result,sizeof result,1))return 8;
    }
    if(doc)free_document(doc);
    return 0;
}
