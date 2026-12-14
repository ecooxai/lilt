/* Offline synthetic entry: no arbitrary document inputs, no browser profile.
 * Reuse the real parser, isolated interpreter transport, DOM validator,
 * layout, and Cairo compositor. The command-line names are fixtures only. */
#include "src/scripts.c"
#include "tests/webgpu/present.h"
#include "build/gpu/web-assets.h"
#include <stdio.h>
#include <sys/wait.h>
static int fail(unsigned line,const char *reason){
    fprintf(stderr,"WebGPU fixture line %u failed: %s\n",line,reason);return 1;
}
#define CHECK(expr) do { if(!(expr))return fail(__LINE__,#expr); } while(0)
static int probe_frame(CanvasLease *lease,ScriptPage *before,ScriptPage *after){
    LgWebFrame *f=&after->web_output;
    CHECK(canvas_valid(lease,before,after));
    uint64_t doc=lease->document;lease->document=doc+1;
    CHECK(!canvas_valid(lease,before,after));lease->document=doc;
    uint32_t generation=lease->generation;lease->generation++;
    CHECK(!canvas_valid(lease,before,after));lease->generation=generation;
    lease->consumed=TRUE;CHECK(!canvas_valid(lease,before,after));lease->consumed=FALSE;
    if(!f->frame){
        f->count=1;CHECK(!canvas_valid(lease,before,after));f->count=0;
        return 0;
    }
    uint32_t saved=f->node;f->node=before->count;
    CHECK(!canvas_valid(lease,before,after));f->node=saved;
    saved=f->frame;f->frame=2;CHECK(!canvas_valid(lease,before,after));f->frame=saved;
    saved=f->width;f->width++;
    CHECK(!canvas_valid(lease,before,after));f->width=saved;
    saved=f->count;f->count=2;CHECK(!canvas_valid(lease,before,after));
    f->count=LG_MAX_VERTICES+3u;CHECK(!canvas_valid(lease,before,after));f->count=saved;
    float red=f->clear[0];f->clear[0]=NAN;CHECK(!canvas_valid(lease,before,after));f->clear[0]=red;
    if(f->count){
        float x=f->vertices[0].x;f->vertices[0].x=INFINITY;
        CHECK(!canvas_valid(lease,before,after));f->vertices[0].x=x;
    }
    CHECK(canvas_valid(lease,before,after));return 0;
}
static int run(unsigned mode,int fixture,const char *tools,gboolean v8){
    LgCaps caps={0};uint32_t token=g_random_int();
    if(!token)token=1;
    if(mode){
        CHECK(lg_host_query(tools,(LgMode)mode,token,&caps)==LG_OK);
        CHECK((unsigned)caps.mode==mode&&caps.max_texture_2d>=320);
    }
    const unsigned char *sources[]={fixture_demo,fixture_clear,fixture_errors};
    const char *labels[]={"Vertex colors","Attachment clear","Validation and reuse"};
    const char *names[]={"none","vulkan","lavapipe"};
    const char *titles[]={"submitted","clear","validated:38"};
    const char *adapters[]={"No adapter / CPU page", "Vulkan / hardware", "Vulkan / software"};
    g_autofree char *html=g_strdup_printf(
        "<!doctype html><html><head><title>waiting</title><style>"
        "html,body{background:#0d1424;color:#e1ecff;margin:0;font-family:sans-serif}"
        "body{padding:24px}#top{font-size:13px;color:#7ad9c9;margin-bottom:14px}"
        "#name{font-size:22px;font-weight:700;margin-bottom:12px}"
        "#mat{background:#172237;width:320px;height:180px}"
        "canvas{display:block}#legend{font-size:13px;margin-top:12px;color:#b6c8de}"
        "</style></head><body><div id=top>LILT / WEBGPU / LOCAL</div>"
        "<div id=name>%s</div><div id=mat><canvas id=view width=320 height=180></canvas></div>"
        "<div id=legend>%s</div><script>%s</script></body></html>",labels[fixture],adapters[mode],sources[fixture]);
    enable_local_scripts=TRUE;
    Document *d=parse_document("file:///index.html",html,strlen(html));CHECK(d&&!d->truncated);
    d->viewport_w=368;d->viewport_h=342;
    g_autofree ScriptPage *before=g_new0(ScriptPage,1),*after=g_new0(ScriptPage,1);
    g_autoptr(GArray) info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=info};
    CHECK(collect_page(d,before,&set)&&before->scripts==1&&before->local_inputs);
    CHECK(!strcmp(set.text[0],(const char*)sources[fixture]));
    before->capture_allowed=before->capture_all=before->mse_allowed=0;
    before->web_generation=token;before->web_mode=mode;
    CanvasLease lease={before->document_id,token,mode,FALSE};
    save_geometry(d,before);
    Node *published[NODES]={0};int target=-1,mat=-1;
    for(guint i=0;i<before->count;i++){
        published[i]=g_ptr_array_index(d->nodes,before->nodes[i].index);
        if(tag(published[i],"canvas"))target=(int)i;
        if(!strcmp(attr(published[i],"id"),"mat"))mat=(int)i;
    }
    CHECK(target>=0&&mat>=0);
    g_autoptr(GSubprocess) js=local_worker(v8?"lilt-js-gpu-v8":"lilt-js-gpu",NULL);CHECK(js!=NULL);
    ScriptTurn turn;GCancellable *cancel=turn_begin(&turn,js,NULL,2500);
    gboolean ok=worker_ready(js,FALSE,cancel)&&send_document(js,before,&set,cancel);
    g_output_stream_close(g_subprocess_get_stdin_pipe(js),NULL,NULL);
    g_autoptr(GBytes) audio=NULL,video=NULL;
    if(ok)ok=receive(js,after,before->document_id,0,FALSE,cancel,&video,&audio);
    if(ok)ok=g_subprocess_wait_check(js,cancel,NULL);
    ok=turn_end(&turn,js,ok);
    if(!ok)g_subprocess_wait(js,NULL,NULL);
    CHECK(ok&&!audio&&!video&&!after->faults&&!after->timer_ms);
    CHECK(!after->media_action&&!after->media_seek_us&&
          apply_page(d,before,after,published,NULL,NULL));
    CHECK(d->title&&strlen(d->title)<=TITLE);
    if(strcmp(d->title,mode?titles[fixture]:"no-adapter")){
        fprintf(stderr,"Local synthetic outcome %.112s\n",d->title);return fail(__LINE__,"expected DOM result");
    }
    CHECK(mode?(after->web_output.frame==1&&after->web_output.node==(unsigned)target):after->web_output.frame==0);
    CHECK(!probe_frame(&lease,before,after));
    CHECK(canvas_present(&lease,tools,before,after,published));
    CHECK(!canvas_present(&lease,tools,before,after,published));
    Node *n=published[target],*matte=published[mat];
    CHECK((n->pix!=NULL)==(mode!=0));
    g_autofree char *path=g_strdup_printf("tmp/webgpu/%s-%d.png",names[mode],fixture);
    CHECK(snapshot(d,path,368,342,NULL));
    Node *measure=mode?n:matte;
    CHECK(measure->w==320&&measure->h==180);
    printf("mode=%s case=%d title=%s frame=%u vertices=%u x=%.1f y=%.1f width=%.1f height=%.1f\n",
           names[mode],fixture,d->title,after->web_output.frame,after->web_output.count,
           measure->x,measure->y,measure->w,measure->h);
    free_document(d);return 0;
}
int main(int argc,char **argv){
    CHECK(argc==3||(argc==4&&!strcmp(argv[3],"--v8")));
    unsigned mode=!strcmp(argv[1],"hardware")?LG_HARDWARE:!strcmp(argv[1],"cpu")?LG_SOFTWARE:0;
    CHECK(mode||!strcmp(argv[1],"none"));
    CHECK(strlen(argv[2])==1&&argv[2][0]>='0'&&argv[2][0]<='2');
    g_autofree char *exe=g_file_read_link("/proc/self/exe",NULL);CHECK(exe!=NULL);
    g_autofree char *root=g_path_get_dirname(exe);
    g_autofree char *tools=g_build_filename(root,"gpu",NULL);
    CHECK(g_mkdir_with_parents("tmp/webgpu",0700)==0);
    return run(mode,argv[2][0]-'0',tools,argc==4);
}
