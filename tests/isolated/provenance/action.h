/* No title, fixture ID or class oracle. Count actual connected videos,
 * fully visible media/control rectangles and offscreen RGB changes. The
 * only action in this private profile is one expressly assigned test tap. */
enum { W=800,H=600 };
static ScriptPage *prior;
static Node *published[NODES];
static uint32_t before[W*H];
static unsigned button=UINT32_MAX,ended;
static int attached(const Node *n){
    unsigned depth=0;
    while(n&&n->parent&&depth++<WIRE_NODES)n=n->parent;
    return n==document->root;
}
static int visible(Node *n){
    return n&&n->laid_out&&n->w>=16&&n->h>=16&&n->x>=0&&n->y>=0&&
           n->x+n->w<=W&&n->y+n->h<=H&&
           field_at(document,n->x+n->w/2,n->y+n->h/2)==n;
}
static int surface(const ScriptPage *p){
    for(unsigned i=0;i<p->count;i++){
        Node *n=published[i];
        if(!n)return 0;
        n->scriptable=live_control(document,n);
    }
    cairo_surface_t *surf=cairo_image_surface_create(CAIRO_FORMAT_RGB24,W,H);
    cairo_t *cr=cairo_create(surf);
    render(document,cr,W,H);cairo_surface_flush(surf);
    int stride=cairo_image_surface_get_stride(surf);
    const unsigned char *data=cairo_image_surface_get_data(surf);
    int ok=data&&stride>=W*4&&!cairo_status(cr)&&!cairo_surface_status(surf)&&!document->truncated;
    unsigned taps=0,movies=0,shown=0,index=UINT32_MAX;
    int relabeled=0;
    if(ok)for(unsigned i=0;i<p->count;i++){
        Node *n=published[i];
        if(!attached(n))continue;
        if(tag(n,"video")){
            movies++;
            if(!visible(n)||n->pix||n->virtual_frame)continue;
            /* Empty Cairo video backdrop. Not a decoded frame. */
            unsigned checks=0;
            for(unsigned v=0;v<2;v++)for(unsigned u=0;u<2;u++){
                unsigned x=(unsigned)(n->x+n->w*(u?.8:.2));
                unsigned y=(unsigned)(n->y+n->h*(v?.8:.2));
                uint32_t px=((const uint32_t *)(data+y*stride))[x];
                unsigned r=(px>>16)&255,g=(px>>8)&255,b=px&255;
                if(r>=19&&r<=21&&g>=29&&g<=32&&b>=34&&b<=37)checks++;
            }
            if(checks==4)shown++;
        }else if(tag(n,"button")&&visible(n)&&n->scriptable&&!field_disabled(n)&&
                 native_control(n)==SCRIPT_CLICK&&p->nodes[i].field==SCRIPT_CLICK){
            g_autofree char *label=field_label(n);
            if(!g_ascii_strcasecmp(label,"Play")||!g_ascii_strcasecmp(attr(n,"aria-label"),"Play")){
                index=i;taps++;
            }else if(state.tap&&button==i&&label&&*label)relabeled=1;
        }
    }
    if(ok)for(unsigned y=0;y<H;y++){
        const uint32_t *row=(const uint32_t *)(data+y*stride);
        for(unsigned x=0;x<W;x++){
            uint32_t rgb=row[x]&0xffffffu;
            if(!state.frames)before[y*W+x]=rgb;
            else state.changed+=before[y*W+x]!=rgb;
        }
    }
    cairo_destroy(cr);cairo_surface_destroy(surf);
    if(!ok)return 0;
    if(!state.frames){
        state.attached=movies;state.paint=shown;state.buttons=taps;
        if(assignment.mode&&movies==1&&shown==1&&taps==1&&!state.initial&&!p->faults&&
           !state.first_throw)button=index;
    }else{
        /* Count only the observed transition. No playback inference. */
        state.ack=state.tap&&movies==1&&shown==1&&!taps&&relabeled&&
                  !p->faults&&!state.first_throw&&state.changed>0;
    }
    return 1;
}
int session_transfer(void *ptr,size_t size,int output){
    if(!prior||!ptr||ended||!live_challenge(&challenge))return -1;
    if(!output){
        if(size!=sizeof(ScriptAction)||state.frames!=state.tap+1)return -1;
        if(state.frames==2||button==UINT32_MAX){ended=1;return -1;}
        if(button>=prior->count||!visible(published[button]))return -1;
        *(ScriptAction *)ptr=(ScriptAction){.document_id=prior->document_id,
            .abi=SCRIPT_ABI,.sequence=1,.event=SCRIPT_CLICK,.target=button,.viewport=prior->viewport};
        state.tap=1;
        return 0;
    }
    const ScriptPage *p=ptr;
    if(state.frames>1||state.frames!=state.tap||size<SCRIPT_HEADER||size>sizeof *p||
       p->frame_bytes!=size||!wire_identify(p,state.frames?FRAME_ACTION:FRAME_INITIAL,
                                         prior->document_id,state.frames)||
       p->scripts!=catalog.slots||memcmp(p->offsets,prior->offsets,sizeof p->offsets)||
       p->media_action||p->media_seek_us||p->audio.bytes||p->clip.bytes||
       p->prefix_bytes||p->audio_bytes||p->hidden||!viewport_same(p->viewport,prior->viewport))return -1;
    state.code=TX_COMMIT;
    if(!apply_page(document,prior,p,published,NULL,NULL))return -1;
    state.faults=p->faults;
    state.code=TX_PAINT;
    if(!surface(p))return -1;
    state.frames++;
    memcpy(prior,p,size);
    state.code=TX_REALM;
    return 0;
}
static unsigned launch(LiltProgramPlan *plan){
    g_autofree ScriptPage *in=g_new0(ScriptPage,1);
    g_autoptr(GArray) info=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=info};
    document->viewport_w=W;document->viewport_h=H;
    if(!collect_page(document,in,&set)||in->scripts!=catalog.slots||info->len!=catalog.slots||
       !in->count||in->count!=catalog.nodes||in->offsets[in->scripts]!=plan->extent[0]||
       *in->onload||in->local_inline||in->local_inputs||in->capture_allowed||in->capture_all||
       in->mse_allowed||in->progressive||!wire_seal(in,FRAME_DOCUMENT,0))return TX_WIRE;
    for(unsigned i=0;i<in->count;i++){
        published[i]=g_ptr_array_index(document->nodes,in->nodes[i].index);
        if(tag(published[i],"video")&&attached(published[i]))state.initial++;
    }
    for(unsigned k=0;k<in->scripts;k++){
        const ProgramInfo *n=&g_array_index(info,ProgramInfo,k);
        unsigned r=catalog.map[k].role;
        unsigned kind=r==SLOT_DATA?SCRIPT_STATE:r==SLOT_ASYNC?CLASSIC_ASYNC:
                      r==SLOT_DEFER?CLASSIC_DEFER:CLASSIC_SYNC;
        const Node *node=program[k];
        if(!program_valid(n,in->count,k?orders[k-1]:0)||n->order!=orders[k]||
           n->kind!=kind||n->parent>=in->count||published[n->parent]!=node->parent||
           strcmp(n->id,attr(node,"id"))||strcmp(n->type,attr(node,"type"))||
           strcmp(n->source,attr(node,"src"))||strcmp(n->integrity,attr(node,"integrity"))||
           strcmp(n->url,node->script_url?node->script_url:"")||
           in->offsets[k+1]-in->offsets[k]!=plan->length[k]+1||set.text[k]!=node->script)return TX_WIRE;
    }
    save_geometry(document,in);
    if(document->truncated||!live_challenge(&challenge))return TX_BUDGET;
    prior=in;state.code=TX_REALM;
    ScriptPage *out=NULL;
    int ok=run_realm(in,(ProgramInfo *)info->data,set.text,&out);
    prior=NULL;
    state.attempts=metrics.attempted;
    if(!ok||out||!ended||!live_challenge(&challenge)||
       state.attempts!=catalog.slots-catalog.states||state.frames!=state.tap+1)return state.code;
    return TX_OK;
}
