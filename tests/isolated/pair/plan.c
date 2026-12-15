/* Local-only, purpose-built acceptance grammar for the two-arm barrier.
 * It does not consult any URL catalog, resolver, device or desktop. */
#include "src/dom.c"
#include "tests/observer/observe.h"
#include "wire.h"
ObserverResult *trial_metrics;
Outcome *pair_trace;
#include "src/scripts.c"
#include "src/classic_policy.h"

#define REMOTE "https://lilt.invalid"
#define ADDRESS REMOTE "/lesson"
#define POLICY "default-src 'none'; script-src 'self'; object-src 'none'; base-uri 'none'"
static Document *doc;
static ScriptPage *input;
static ProgramSet sources;
static Prepared ready;
static unsigned phases[MAX_SLOTS];
static ObserverResult stats;
static uint64_t deadline;

typedef struct {const unsigned char *p;size_t size;} Reader;
static int numbers(Reader *c,uint32_t *words,size_t count){
    size_t n=count*sizeof *words;
    if(c->size<n)return 0;
    memcpy(words,c->p,n);c->p+=n;c->size-=n;
    return 1;
}
static char *text_piece(Reader *c,size_t n,size_t limit){
    if(!n||n>limit||n>c->size||!g_utf8_validate((const char *)c->p,n,NULL))return NULL;
    char *s=g_strndup((const char *)c->p,n);
    c->p+=n;c->size-=n;
    return s;
}
static int stage_page(const Grant *,Prepared *,unsigned,unsigned,GChecksum *);
#ifdef LILT_PAIR_ADMISSION
#include "check/admit.h"
#else
static int slot(Reader *c,GChecksum *common,const char *html,guint length,Node *n,
                unsigned ordinal,unsigned target,unsigned role){
    const char *src=attr(n,"src");
    const gboolean candidate=ordinal==target;
    char name[12],ordinary[20];
    g_snprintf(name,sizeof name,"s%u",ordinal);
    g_snprintf(ordinary,sizeof ordinary,"/s%u.js",ordinal);
    if(!n->parent||n->parent->parent!=doc->body||!tag(n->parent,"div")||
       strcmp(attr(n->parent,"id"),"tray")||strcmp(attr(n,"id"),name)||
       n->script||n->script_url||n->raw_length||!n->raw_offset||n->raw_offset>length||
       template_content(n))return 0;
    if(candidate){
        if(strcmp(src,"/provider")&&strcmp(src,"/library.bin"))return 0;
    }else if(strcmp(src,ordinary))return 0;
    unsigned phase=field_has(n,"async")?ASYNC:field_has(n,"defer")?POST_PARSE:EARLY;
    g_autofree char *tag_text=g_strdup_printf("<script id=\"%s\" src=\"%s\"%s>",
        name,src,phase==ASYNC?" async":phase==POST_PARSE?" defer":"");
    size_t opening=strlen(tag_text);
    if(opening>n->raw_offset||length-n->raw_offset<9||
       memcmp(html+n->raw_offset-opening,tag_text,opening)||
       memcmp(html+n->raw_offset,"</script>",9))return 0;
    g_autofree char *address=resolve_url(ADDRESS,src);
    if(!address||!origin_allows(&doc->origin,address)||!policy_url(doc,CSP_SCRIPT_ELEM,address))return 0;
    uint32_t record[6];
    const unsigned char *begin=c->p;
    if(!numbers(c,record,6)||record[0]!=ordinal||record[1]!=phase)return 0;
    phases[ordinal-1]=phase;
    if(candidate){
        /* This is the *only* exclusion from common bytes. The DOM and
         * parser phase bind it even when there is no executable grant. */
        uint32_t normalized[]={ordinal,phase,0,0,0,0};
        g_checksum_update(common,(const unsigned char *)normalized,sizeof normalized);
        if(role==1)return !memcmp(record,normalized,sizeof normalized);
    }
    if(record[2]!=200)return 0;
    g_autofree char *url=text_piece(c,record[3],128);
    g_autofree char *mime=text_piece(c,record[4],48);
    g_autofree char *body=text_piece(c,record[5],4096);
    if(!url||!mime||!body||strcmp(url,address)||strcmp(mime,"text/javascript"))return 0;
    g_autoptr(GBytes) data=g_bytes_new_static(body,record[5]);
    Response r={.status=200,.url=url,.mime=mime,.body=data};
    if(!classic_source(doc,n,&r,4097))return 0;
    if(!candidate)g_checksum_update(common,begin,c->p-begin);
    return 1;
}
int pair_plan(const Grant *g,const unsigned char *packet,Prepared *out){
    (void)inline_source;
    if(doc||input)return 0;
    Reader c={packet,g->bytes};
    uint32_t words[8];
    if(!numbers(&c,words,8)||words[0]!=CASE||words[1]!=g->role||
       words[2]!=g->example||words[7])return 0;
    unsigned count=words[3],target=words[4];
    if(count<4||count>MAX_SLOTS||target<=1||target>=count)return 0;
    g_autofree char *csp=text_piece(&c,words[5],256);
    g_autofree char *html=text_piece(&c,words[6],2048);
    if(!csp||strcmp(csp,POLICY)||!html)return 0;
    g_autoptr(GChecksum) common=g_checksum_new(G_CHECKSUM_SHA256);
    if(!common)return 0;
    g_checksum_update(common,packet+8,c.p-(packet+8));
    Response response={.status=200,.url=ADDRESS,.csp=csp,.mime="text/html"};
    doc=parse_mode(ADDRESS,html,words[6],FALSE,csp,FALSE,NULL,NULL);
    if(!classic_document(doc,&response)||!doc->body||strcmp(doc->title,"initial"))return 0;
    doc->viewport_w=800;doc->viewport_h=600;
    unsigned seen=0;
    for(guint i=0;i<doc->nodes->len;i++){
        Node *n=g_ptr_array_index(doc->nodes,i);
        if(!tag(n,"script"))continue;
        if(++seen>count||!slot(&c,common,html,words[6],n,seen,target,g->role))return 0;
    }
    if(c.size||seen!=count)return 0;
    return stage_page(g,out,count,target,common);
}
#endif
static int stage_page(const Grant *g,Prepared *out,unsigned count,unsigned target,GChecksum *common){
    input=g_new0(ScriptPage,1);
    sources.info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    if(!collect_page(doc,input,&sources)||input->scripts!=count||!input->count||
       input->mse_allowed||input->capture_allowed||input->capture_all||
       input->local_inputs||input->local_inline||*input->onload||
       !wire_seal(input,FRAME_DOCUMENT,0))return 0;
    unsigned inert=0,order=0;
    for(unsigned i=0;i<count;i++){
        const ProgramInfo *s=&g_array_index(sources.info,ProgramInfo,i);
        int blocked=i+1==target&&g->role==1;
        unsigned kind=blocked?SCRIPT_DESCRIPTOR:phases[i]==ASYNC?CLASSIC_ASYNC:
                      phases[i]==POST_PARSE?CLASSIC_DEFER:CLASSIC_SYNC;
#ifdef LILT_PAIR_ADMISSION
        if(phases[i]==STATE_DATA)kind=SCRIPT_STATE;
        if(!mapped(i,s,blocked))return 0;
#endif
        if(!program_valid(s,input->count,order)||s->kind!=kind||input->descriptor[i]!=blocked||
           !!sources.text[i]==blocked||s->parent>=input->count||
           strcmp(input->nodes[s->parent].id,"tray")||
           (!blocked&&strlen(sources.text[i])+1!=input->offsets[i+1]-input->offsets[i]))return 0;
        order=s->order;inert+=blocked;
#ifdef LILT_PAIR_ADMISSION
        inert+=kind==SCRIPT_STATE;
#endif
    }
    ready=(Prepared){.magic=PREPARED,.role=g->role,.example=g->example,.slots=count,
          .candidate=target,.executable=count-inert,.descriptors=inert,.nodes=input->count};
    gsize n=32;
    g_checksum_get_digest(common,ready.common,&n);
    if(n!=32)return 0;
    deadline=g->due_ns;*out=ready;
    return 1;
}
int pair_dispatch(Outcome *out){
    if(!input||!doc||pair_trace||!deadline||(uint64_t)g_get_monotonic_time()*1000>=deadline)return 0;
    trial_metrics=&stats;pair_trace=out;
    *out=(Outcome){.magic=COMPLETE,.role=ready.role,.example=ready.example,.slots=ready.slots};
    for(unsigned i=0;i<ready.slots;i++){
        out->turn[i].phase=phases[i];
        if(input->descriptor[i]||phases[i]==STATE_DATA)out->turn[i].end=INERT;
    }
    Node *visible[NODES]={0};
    for(unsigned i=0;i<input->count;i++)
        visible[i]=g_ptr_array_index(doc->nodes,input->nodes[i].index);
    ScriptPage *reply=NULL;
    if(!run_realm(input,(const ProgramInfo *)sources.info->data,sources.text,&reply)||
       !wire_identify(reply,FRAME_INITIAL,input->document_id,0)||reply->media_action||
       reply->media_seek_us||reply->clip.bytes||reply->audio.bytes||
       !apply_page(doc,input,reply,visible,NULL,NULL)||stats.attempted!=out->attempts)return 0;
    out->failures=reply->faults;
    out->marker=!strcmp(doc->title,"read")?2:!strcmp(doc->title,"unread")?1:0;
    return out->marker!=0;
}
void pair_teardown(void){
    if(doc)free_document(doc);
    g_free(input);
    if(sources.info)g_array_unref(sources.info);
}
