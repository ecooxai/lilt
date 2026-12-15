/* Finite private controls only. A parent may request a predeclared case
 * number, not an address, policy, script, grant, or publishable observer. */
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
#if !defined(LILT_SEALED_STILL) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER)
#error No external, attached or V8 mode
#endif
enum { PROFILE=0x54544631, SAMPLE_MAX=8192 };
typedef struct {
    uint32_t size,count;
    const char *nonce,*hash;
    const char *fields[TT_LAYERS+2];
} Control;
typedef struct {
    uint32_t stop,layers,required,lists,size,attempted,faults,marker,title,shape;
} Answer;
static Answer out;
TTProfile tt_profile;
#include "samples.h"

static int leaf(const Node *n,const char *expected){
    return n&&n->first&&n->first==n->last&&tag(n->first,"#text")&&
        !g_strcmp0(n->first->text,expected);
}
static int run_trial(Document *d,const char *source,size_t size){
    if(!d||d->truncated||d->policy_incomplete||!d->origin.document_id||!d->policy||
       !origin_allows(&d->origin,"https://lilt.invalid/lesson")||
       strcmp(d->base,d->url)||strcmp(d->title,"Initial"))return 3;
    Node *script=NULL,*view=NULL,*marker=NULL;
    for(unsigned i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(tag(n,"script")){
            if(script||n->script||n->script_url||field_has(n,"src")||n->raw_length!=size)return 3;
            script=n;
        }
        if(!strcmp(attr(n,"id"),"view"))view=n;
        if(!strcmp(attr(n,"id"),"marker"))marker=n;
    }
    if(!script||!policy_inline(d,CSP_SCRIPT_ELEM,script,source)||
       !leaf(view,"Before")||!leaf(marker,"Waiting"))return 4;
    script->script=g_strndup(source,size);
    d->viewport_w=800;d->viewport_h=600;
    g_autofree ScriptPage *input=g_new0(ScriptPage,1);
    g_autoptr(GArray) records=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet sources={.info=records};
    if(!collect_page(d,input,&sources)||input->scripts!=1||input->offsets[1]!=out.size||
       !wire_seal(input,FRAME_DOCUMENT,0)||*input->onload||input->local_inline||
       input->local_inputs||input->capture_allowed||input->capture_all||input->mse_allowed)return 5;
    Node *nodes[NODES]={0};
    for(unsigned i=0;i<input->count;i++)nodes[i]=g_ptr_array_index(d->nodes,input->nodes[i].index);
    ScriptPage *reply=NULL;
    int ok=run_realm(input,(ProgramInfo *)records->data,sources.text,&reply);
    out.attempted=metrics.attempted;out.faults=ok&&reply?reply->faults:0;
    if(!ok||!reply||!wire_identify(reply,FRAME_INITIAL,input->document_id,0)||reply->media_action||
       reply->media_seek_us||reply->clip.bytes||reply->audio.bytes)return 6;
    if(!apply_page(d,input,reply,nodes,NULL,NULL))return 7;
    out.title=!strcmp(d->title,"Verified");
    out.marker=marker->parent==d->body&&leaf(marker,"Finished");
    if(view->parent!=d->body)return 8;
    if(leaf(view,"Before"))out.shape=1;
    else if(view->first&&view->first==view->last&&tag(view->first,"span")&&
            leaf(view->first,"After"))out.shape=2;
    return 0;
}
static int run_source(const Control *a,const char *source){
    g_autofree char *joined=g_strjoinv(",",(char **)a->fields);
    g_autofree char *html=g_strdup_printf("<!doctype html><html><head><title>Initial</title></head>"
      "<body><div id=\"view\">Before</div><div id=\"marker\">Waiting</div>"
      "<script nonce=\"%s\">%s</script></body></html>",a->nonce,source);
    Document *d=parse_mode("https://lilt.invalid/lesson",html,strlen(html),FALSE,joined,FALSE,NULL,NULL);
    int result=run_trial(d,source,a->size);
    free_document(d);
    return result;
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 4;
    uint32_t hello[]={PROFILE,PROGRAM,SAMPLE_MAX,sizeof(Answer)};
    uint32_t index;
    if(transfer(hello,sizeof hello,1)||transfer(&index,sizeof index,0)||index>=G_N_ELEMENTS(fixtures))return 5;
    const Control *test=fixtures+index;
    LiltProgramPlan plan={0};
    /* The script is not submitted until both size and policy pass. */
    if(!plan_script(&plan,test->size,0,0)||test->size>SAMPLE_MAX)out.stop=1;
    else if(!tt_compile(&tt_profile,test->fields,test->count,test->nonce))out.stop=2;
    else{
        out.layers=tt_profile.layers;out.required=tt_profile.required;
        out.lists=tt_profile.lists;out.size=plan.extent[1];
    }
    if(transfer(&out,sizeof out,1))return 6;
    if(out.stop)return 0;
    char text[SAMPLE_MAX+1]={0},extra;
    if(transfer(text,test->size,0)||read(0,&extra,1)!=0||!g_utf8_validate(text,test->size,NULL))return 7;
    g_autofree char *identity=g_compute_checksum_for_data(G_CHECKSUM_SHA256,(const unsigned char *)text,test->size);
    if(!identity||strcmp(test->hash,identity))return 8;
    out.stop=run_source(test,text);
    return transfer(&out,sizeof out,1)?9:0;
}
