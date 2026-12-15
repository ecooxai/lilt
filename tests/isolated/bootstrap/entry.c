/* One authored HTTPS document with one same-origin external classic. Only
 * immutable, pinned document+policy+resource tuples enter a fresh runtime.
 * The viewer, regular browser, network and media subsystem are not linked. */
#define _GNU_SOURCE
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include "src/dom.c"
static ObserverResult metrics;
ObserverResult *trial_metrics=&metrics;
#include "src/scripts.c"
#include "src/program_plan.h"
#include "src/classic_policy.h"
#include "src/typed_policy.h"
#include "types.h"
#if !defined(LILT_SEALED_STILL) || !defined(LILT_BOOTSTRAP_SESSION) || defined(LILT_BUNDLE_FRAME) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER)
#error Only the private pinned typed session
#endif
_Static_assert(PROGRAM==4194304&&SCRIPT_LIMIT==96&&WIRE_NODES==256,"budget");
TTProfile tt_profile;
static uint64_t deadline;
static Outcome result;
static Document *doc;
static Node *player,*signal_node,*slots[SLOT_COUNT],*wire_nodes[NODES];
static ScriptPage *prior;
static unsigned frame_count,button=UINT32_MAX,ended;
static int timely(void){
    uint64_t now=(uint64_t)g_get_monotonic_time()*1000u;
    return deadline>now&&deadline-now<=2400000000ull;
}
enum { WIDTH=800, HEIGHT=600, PANEL=112*28 };
static unsigned positions[PANEL];
static unsigned color_area(cairo_surface_t *surface,uint32_t color){
    unsigned hits=0;
    const unsigned char *src=cairo_image_surface_get_data(surface);
    int stride=cairo_image_surface_get_stride(surface);
    if(!src||stride<WIDTH*4)return 0;
    for(unsigned y=0;y<HEIGHT;y++){
        const uint32_t *row=(const uint32_t *)(src+y*stride);
        for(unsigned x=0;x<WIDTH;x++)if((row[x]&0xffffff)==color){
            if(hits>=PANEL)return UINT32_MAX;
            if(!frame_count)positions[hits]=y*WIDTH+x;
            else if(positions[hits]!=y*WIDTH+x)return UINT32_MAX;
            hits++;
        }
    }
    return hits;
}
static int hit(Node *n,int width,int height){
    return n&&n->laid_out&&n->w==width&&n->h==height&&n->x>=0&&n->y>=0&&
           n->x+n->w<=WIDTH&&n->y+n->h<=HEIGHT&&
           field_at(doc,n->x+n->w/2,n->y+n->h/2)==n;
}
/* Check raster content as well as hit geometry. This is the built-in
 * empty media surface, never a decoded video frame. */
static int placeholder(cairo_surface_t *surface,Node *n){
    if(!hit(n,384,216))return 0;
    int stride=cairo_image_surface_get_stride(surface);
    const unsigned char *data=cairo_image_surface_get_data(surface);
    if(!data||stride<WIDTH*4)return 0;
    for(unsigned y=0;y<2;y++)for(unsigned x=0;x<2;x++){
        const uint32_t *row=(const uint32_t *)(data+((unsigned)n->y+24+y*168)*stride);
        uint32_t color=row[(unsigned)n->x+24+x*336];
        unsigned r=(color>>16)&255,g=(color>>8)&255,b=color&255;
        if(r<19||r>21||g<29||g>32||b<34||b>37)return 0;
    }
    return 1;
}
/* The test signal is independent of the video placeholder, title and control
 * label. A movie painted without a useful hit target is not a positive. */
static int paint(const ScriptPage *p){
    Node *clip=NULL,*tap=NULL;
    unsigned index=UINT32_MAX;
    if(player->parent!=doc->body||signal_node->parent!=doc->body)return 0;
    for(unsigned i=0;i<p->count;i++){
        Node *n=wire_nodes[i];
        if(!n)return 0;
        n->scriptable=live_control(doc,n);
        if(n->parent!=player)continue;
        if(tag(n,"video")){
            if(clip||g_strcmp0(attr(n,"id"),"clip")||n->virtual_frame||n->pix||field_has(n,"src"))return 0;
            clip=n;
        }
        if(tag(n,"button")){
            if(tap||g_strcmp0(attr(n,"id"),"request"))return 0;
            tap=n;index=i;
        }
    }
    if(!tap||!player->first||!tag(player->first,"span"))return 0;
    cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,WIDTH,HEIGHT);
    cairo_t *cr=cairo_create(surface);
    render(doc,cr,WIDTH,HEIGHT);
    cairo_surface_flush(surface);
    int valid=!doc->truncated&&!cairo_status(cr)&&!cairo_surface_status(surface);
    unsigned ready=valid?color_area(surface,0x148bac):0;
    unsigned asked=valid?color_area(surface,0x269856):0;
    int shown=valid&&placeholder(surface,clip);
    cairo_destroy(cr);cairo_surface_destroy(surface);
    if(!valid||field_at(doc,WIDTH-1,HEIGHT-1))return 0;
    g_autofree char *label=field_label(tap);
    int target=shown&&hit(tap,128,48)&&tap->scriptable&&!field_disabled(tap)&&
               !field_has(tap,"disabled")&&native_control(tap)==SCRIPT_CLICK&&
               p->nodes[index].field==SCRIPT_CLICK;
    if(!frame_count){
        if(g_strcmp0(doc->title,"Ready")||g_strcmp0(label,"Play")||ready!=PANEL||asked)return 0;
        result.initial=1;result.attached=!!clip;result.paint=shown;result.control=target;
        if(target)button=index;
    }else{
        if(!target||index!=button||!result.actions)return 0;
        if(!g_strcmp0(doc->title,"Requested")&&!g_strcmp0(label,"Requested")&&
           !g_strcmp0(attr(signal_node,"class"),"requested")&&asked==PANEL&&!ready){
            result.ack=1;result.changed=asked;
        }else if(g_strcmp0(doc->title,"Ready")||g_strcmp0(label,"Play")||ready!=PANEL||asked)return 0;
    }
    return 1;
}
/* Real script action and wire projection. The input is selected by a hit test
 * on freshly laid out controls, not a JS-generated dispatch or autoplay. */
int session_transfer(void *ptr,size_t size,int output){
    if(!prior||!ptr||ended||!timely())return -1;
    if(!output){
        if(size!=sizeof(ScriptAction)||frame_count!=result.actions+1)return -1;
        if(frame_count==2||button==UINT32_MAX){ended=1;return -1;}
        if(button>=prior->count||!hit(wire_nodes[button],128,48))return -1;
        *(ScriptAction *)ptr=(ScriptAction){.document_id=prior->document_id,
            .abi=SCRIPT_ABI,.sequence=1,.event=SCRIPT_CLICK,.target=button,.viewport=prior->viewport};
        result.actions=1;
        return 0;
    }
    const ScriptPage *p=ptr;
    if(size>=SCRIPT_HEADER)result.faults=p->faults;
    if(frame_count>1||frame_count!=result.actions||size<SCRIPT_HEADER||size>sizeof *p||
       p->frame_bytes!=size||!wire_identify(p,frame_count?FRAME_ACTION:FRAME_INITIAL,
                                         prior->document_id,frame_count)||
       p->scripts!=SLOT_COUNT||p->faults||p->media_action||p->media_seek_us||
       p->audio.bytes||p->clip.bytes||p->prefix_bytes||p->audio_bytes||p->timer_ms||
       p->hidden||!viewport_same(p->viewport,prior->viewport))return -1;
    result.stop=COMMIT;
    if(!apply_page(doc,prior,p,wire_nodes,NULL,NULL))return -1;
    result.stop=BOUNDS;
    if(!paint(p))return -1;
    frame_count++;
    memcpy(prior,p,size);
    result.stop=SCRIPT;
    return 0;
}
static unsigned evaluate(const Source *page,const Source *asset){
    const char *names[]={"intro","model","boot","end"};
    unsigned order[SLOT_COUNT]={0};
    LiltProgramPlan plan={0};
    g_autofree char *csp=g_strjoinv(",",(char **)page->fields);
    doc=parse_mode(page->url,page->text,page->size,FALSE,csp,FALSE,NULL,NULL);
    if(!doc||doc->truncated||doc->policy_incomplete||!doc->policy||!doc->body||
       strcmp(doc->url,page->url)||strcmp(doc->base,page->url)||
       !doc->origin.document_id||!origin_allows(&doc->origin,asset->url))return POLICY;
    unsigned last=0;
    for(unsigned i=0;i<doc->nodes->len;i++){
        Node *n=g_ptr_array_index(doc->nodes,i);
        if(tag(n,"video")||tag(n,"button")||tag(n,"base")||tag(n,"meta")||
           tag(n,"template")||n->script||n->script_url)return ORDINAL;
        if(tag(n,"section")&&!strcmp(attr(n,"id"),"player"))player=n;
        if(tag(n,"div")&&!strcmp(attr(n,"id"),"signal"))signal_node=n;
        if(!tag(n,"script"))continue;
        unsigned k=plan.slots;
        if(k>=SLOT_COUNT||n->parent!=doc->body||strcmp(attr(n,"id"),names[k])||
           n->raw_offset<=last||n->raw_offset>page->size||n->raw_length>page->size-n->raw_offset||
           field_has(n,"src")!=(k==2)||field_has(n,"integrity")!=(k==2))return ORDINAL;
        last=n->raw_offset+n->raw_length;
        slots[k]=n;order[k]=i+1;
        if(!plan_script(&plan,k==2?asset->size:n->raw_length,k==1,0))return BUDGET;
        if(k!=1){
            TTProfile profile;
            if(!tt_compile(&profile,(const char *const *)page->fields,page->count,attr(n,"nonce"))||
               profile.layers!=3||!profile.required||profile.lists!=1)return POLICY;
            if(!k)tt_profile=profile;
            else if(memcmp(&profile,&tt_profile,sizeof profile))return POLICY;
        }else if(strcmp(attr(n,"type"),"application/json"))return ORDINAL;
        if(k==2){
            g_autofree char *url=resolve_url(doc->base,attr(n,"src"));
            if(n->raw_length||strcmp(attr(n,"src"),"/controller.js")||g_strcmp0(url,asset->url))return ORDINAL;
        }else{
            n->script=g_strndup(page->text+n->raw_offset,n->raw_length);
            if(k!=1&&!policy_inline(doc,CSP_SCRIPT_ELEM,n,n->script))return POLICY;
        }
    }
    if(plan.slots!=SLOT_COUNT||!player||!signal_node||player->first)return ORDINAL;
    result.slots=plan.slots;result.packed=plan.extent[0];
    g_autoptr(GBytes) b=g_bytes_new_static(asset->text,asset->size);
    Response resource={.status=200,.mime="text/javascript",.url=asset->url,.body=b};
    if(!classic_source(doc,slots[2],&resource,plan.length[2]+1))return INTEGRITY;
    if(!pinned(page,asset))return RECEIPT;
    doc->viewport_w=WIDTH;doc->viewport_h=HEIGHT;
    g_autoptr(GArray) info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=info};
    g_autofree ScriptPage *in=g_new0(ScriptPage,1);
    if(!collect_page(doc,in,&set)||in->scripts!=SLOT_COUNT||info->len!=SLOT_COUNT||
       !in->count||in->count>WIRE_NODES||in->offsets[SLOT_COUNT]!=plan.extent[0]||
       *in->onload||in->local_inline||in->local_inputs||in->capture_allowed||in->capture_all||
       in->mse_allowed||in->progressive||!wire_seal(in,FRAME_DOCUMENT,0))return PACK;
    for(unsigned i=0;i<in->count;i++)wire_nodes[i]=g_ptr_array_index(doc->nodes,in->nodes[i].index);
    for(unsigned k=0;k<SLOT_COUNT;k++){
        const ProgramInfo *n=&g_array_index(info,ProgramInfo,k);
        if(!program_valid(n,in->count,k?order[k-1]:0)||n->order!=order[k]||
           n->kind!=(k==1?SCRIPT_STATE:CLASSIC_SYNC)||n->parent>=in->count||
           wire_nodes[n->parent]!=doc->body||strcmp(n->id,names[k])||
           strcmp(n->source,attr(slots[k],"src"))||strcmp(n->integrity,attr(slots[k],"integrity"))||
           strcmp(n->url,k==2?asset->url:"")||in->offsets[k+1]-in->offsets[k]!=plan.length[k]+1||
           set.text[k]!=slots[k]->script)return PACK;
    }
    if(!timely())return BUDGET;
    save_geometry(doc,in);
    prior=in;result.stop=SCRIPT;
    ScriptPage *out=NULL;
    int ok=run_realm(in,(ProgramInfo *)info->data,set.text,&out);
    prior=NULL;
    result.attempts=metrics.attempted;
    if(!ok||out||!ended||!timely()||result.attempts!=3||!result.initial||
       frame_count!=result.actions+1)return result.stop;
    return FINISHED;
}
int main(int argc,char **argv){
    (void)argv;(void)classic_document;(void)inline_source;
    if(argc!=1||!restricted())return 3;
    uint32_t hello[]={BOOT_ID,PROGRAM,PRIVATE_CAP,sizeof result},size[2];
    Token token;
    if(transfer(hello,sizeof hello,1)||transfer(&deadline,sizeof deadline,0)||!timely()||
       transfer(&token,sizeof token,0)||token.expires<deadline/1000||
       transfer(size,sizeof size,0)||!size[0]||size[0]>PRIVATE_CAP||!size[1]||size[1]>PRIVATE_CAP)return 4;
    g_autofree unsigned char *a=g_malloc(size[0]),*b=g_malloc(size[1]);
    unsigned char end;
    if(transfer(a,size[0],0)||transfer(b,size[1],0)||read(0,&end,1)!=0||!timely())return 5;
    Source page={0},asset={0};
    result.stop=RECEIPT;
    if(decode_receipt(a,size[0],&token,0,&page)&&decode_receipt(b,size[1],&token,1,&asset)&&
       page.port==asset.port)result.stop=evaluate(&page,&asset);
    if(doc)free_document(doc);
    release_source(&page);release_source(&asset);
    return !timely()||transfer(&result,sizeof result,1)?6:0;
}
