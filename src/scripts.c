#define _POSIX_C_SOURCE 200809L
#include "lilt.h"
#include "worker_io.h"
#include "identity.h"
#include "js_choice.h"
#include "controls.h"
#include "script_wire.h"
#include "custom_name.h"
#include "resource_budget.h"
#include "media/mse/mse.h"
#include "media_feed.h"
#include <string.h>

/* Explicit opt-in. This first experimental JS realm is local files only. */
gboolean enable_local_scripts=FALSE;
static gboolean store_string(char *out,size_t size,const char *src){
    return src && g_strlcpy(out,src,size)<size;
}
static gboolean valid(const char *s,size_t limit){
    return memchr(s,0,limit)!=NULL && g_utf8_validate(s,-1,NULL);
}
static void set_attr(Node *n,const char *k,const char *v){
    if(!n->attr)n->attr=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
    g_hash_table_replace(n->attr,g_strdup(k),g_strdup(v));
}
static const char *script_names[]={"id","class","style","media"};
static void save_attributes(Node *n,JNode *o){
    if(!n->attr)return;
    for(int k=0;k<4;k++)if(g_hash_table_contains(n->attr,script_names[k]))o->present|=1u<<k;
    /* Prefer the small writable presentation subset. Other initial attributes
     * are read-only to the host even if changed in the JS realm. */
    GHashTableIter iter;gpointer k,v;unsigned i=0;
    for(int writable=1;writable>=0;writable--){
        g_hash_table_iter_init(&iter,n->attr);
        while(i<EXTRA_ATTRS&&g_hash_table_iter_next(&iter,&k,&v)){
            JAttr *a=&o->attrs[i];
            if(script_presentation(n->name,k)!=writable||strlen(k)>=sizeof a->name||strlen(v)>=sizeof a->value)continue;
            if(!strcmp(k,"id")||!strcmp(k,"class")||!strcmp(k,"style")||!strcmp(k,"media"))continue;
            store_string(a->name,sizeof a->name,k);store_string(a->value,sizeof a->value,v);
            a->present=1;i++;
        }
    }
}
static guint8 paint_channel(double v){
    return isfinite(v)?(guint8)floor(CLAMP(v,0.,1.)*255.+.5):0;
}
static guint32 paint_rgba(GdkRGBA v){
    return ((guint32)paint_channel(v.red)<<24)|((guint32)paint_channel(v.green)<<16)|
           ((guint32)paint_channel(v.blue)<<8)|paint_channel(v.alpha);
}
static guint8 resolved_display(const Style *s){
    if(s->display==HIDDEN)return ST_NONE;
    if(s->contents)return ST_CONTENTS;
    if(s->flex)return s->inline_box?ST_INLINE_FLEX:ST_FLEX;
    if(s->table_part==TABLE_BOX&&s->inline_box)return ST_INLINE_TABLE;
    if(s->table_part)return ST_TABLE+s->table_part-TABLE_BOX;
    if(s->inline_box)return ST_INLINE_BLOCK;
    if(s->display==LIST)return ST_LIST;
    if(s->display==BLOCK||s->display==RULE)return s->flow_root?ST_FLOW_ROOT:ST_BLOCK;
    return ST_INLINE;
}
static ScriptStyle resolved_style(const Style *s){
    ScriptStyle r={.color=paint_rgba(s->color),.bg=paint_rgba(s->bg),
        .display=resolved_display(s),.position=s->position,.transform=s->transform_text,
        .overflow=s->clip?s->overflow_mode:0,
        .bits=(s->invisible?ST_INVISIBLE:0)|(s->border_box?ST_BORDER_BOX:0)|(s->top_set?ST_TOP:0)|
              (s->left_set?ST_LEFT:0)|(s->bold?ST_BOLD:0)|(s->italic?ST_ITALIC:0)|
              (s->zero_line||s->line>0?ST_LINE:0)|(s->center?ST_CENTER:0)|(s->pre?ST_PRE:0)|
              (s->nowrap?ST_NOWRAP:0)|(s->underline?ST_UNDERLINE:0)|(s->vertical?ST_VERTICAL:0)|
              (s->vertical_ltr?ST_VERTICAL_LTR:0),
        .values={[VAL_WIDTH]=s->width,[VAL_HEIGHT]=s->height,[VAL_FONT]=s->font,[VAL_LINE]=s->line,
                 [VAL_OPACITY]=s->opacity,[VAL_TOP]=s->top,[VAL_LEFT]=s->left,
                 [VAL_SPACING]=s->letter_spacing,[VAL_INDENT]=s->indent,[VAL_RADIUS]=s->radius}};
    for(unsigned i=0;i<4;i++){
        r.values[VAL_MARGIN+i]=s->margin[i];
        r.values[VAL_PADDING+i]=s->padding[i];
        r.values[VAL_BORDER+i]=s->border[i];
    }
    return style_valid(r)?r:(ScriptStyle){0};
}
static ScriptBox layout_of(const Node *n){
    if(!n)return (ScriptBox){0};
    const Style *s=&n->style;
    ScriptStyle css=*n->name=='#'?(ScriptStyle){0}:resolved_style(s);
    if(!n->laid_out||s->contents||s->display==HIDDEN)return (ScriptBox){.resolved=css};
    /* Block widths are content widths, heights include padding and borders.
     * Replaced surfaces are already sized to the emitted paint rectangle. */
    ScriptBox b={.resolved=css,.present=1,.clip=s->clip?(s->clip_only?2:1):0,.x=n->x,.y=n->y,.w=MAX(0.,n->w),.h=MAX(0.,n->h)};
    b.cw=b.iw=b.w;b.ch=b.ih=b.h;
    if(!n->pix&&!tag(n,"video")&&!tag(n,"input")&&!tag(n,"button")&&!tag(n,"select")&&!tag(n,"textarea")){
        b.dx=s->padding[3];b.dy=s->padding[0];
        b.cw=b.iw+s->padding[1]+b.dx;b.w=b.cw+s->border[1]+s->border[3];
        b.ch=MAX(0.,b.h-s->border[0]-s->border[2]);b.ih=MAX(0.,b.ch-b.dy-s->padding[2]);
        b.bx=MIN(b.w-b.cw,s->border[3]);b.by=MIN(b.h-b.ch,s->border[0]);
    }
    return layout_valid(b)?b:(ScriptBox){0};
}
static void save_geometry(Document *doc,ScriptPage *p){
    /* This is the initial layout snapshot, not a synchronous reflow of JS
     * mutations. A second independent render computes the final document. */
    int w=doc->viewport_w>0?doc->viewport_w:800,h=doc->viewport_h>0?doc->viewport_h:600;
    cairo_rectangle_t box={0,0,w,h};
    cairo_surface_t *surface=cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,&box);
    cairo_t *cr=cairo_create(surface);render(doc,cr,w,h);
    cairo_destroy(cr);cairo_surface_destroy(surface);
    for(unsigned k=0;k<p->count;k++){
        JNode *o=&p->nodes[k];Node *n=g_ptr_array_index(doc->nodes,o->index);
        o->box=layout_of(n);
    }
}
static unsigned native_control(const Node *n){
#ifdef LILT_MEDIA_ISOLATED
    if(tag(n,"video"))return SCRIPT_PLAYBACK;
#endif
    if((tag(n,"button")||tag(n,"input"))&&!g_ascii_strcasecmp(attr(n,"type"),"button"))return SCRIPT_CLICK;
    if(field_disabled(n)||field_readonly(n)||!g_ascii_strcasecmp(attr(n,"autocomplete"),"off"))return 0;
    Field kind=field_kind(n);
    if(kind==FIELD_AREA)return SCRIPT_INPUT;
    if(kind==FIELD_TEXT){
        const char *type=attr(n,"type");
        if(!*type||!g_ascii_strcasecmp(type,"text")||!g_ascii_strcasecmp(type,"search"))return SCRIPT_INPUT;
    }
    if(kind==FIELD_SELECT)return SCRIPT_SELECT;
    if(kind==FIELD_CHECK)return SCRIPT_CHECK;
    return 0;
}
/* Borrow the DOM-owned UTF-8 program bytes only until the initial write.
 * Descriptors grow with actual program count, not the document limit. */
typedef struct { const char *text[SCRIPT_LIMIT]; GArray *info; } ProgramSet;
/* Preserve the individual order of mixed light text for potential slot
 * assignment. A sole text leaf can still use the compact representation. */
static gboolean mixed_light(const Node *n){
    return n&&n->first&&n->first->next&&shadow_host_tag(n->name);
}
static gboolean collect_page(Document *doc,ScriptPage *p,ProgramSet *set){
    p->abi=SCRIPT_ABI;p->hidden=!!doc->script_hidden;
    /* Only authorized execution paths call collect_page. CSS observes the
     * capability, not whether a particular source executed successfully. */
    doc->script_capable=TRUE;
    p->viewport=document_viewport(doc);
    if(!viewport_valid(p->viewport))return FALSE;
    p->local_inputs=!!g_str_has_prefix(doc->url,"file:///");
#if LILT_FILE_CLASSIC
    p->local_inline=p->local_inputs&&enable_local_scripts&&!doc->policy&&!doc->policy_incomplete&&!doc->truncated;
#endif
    p->capture_allowed=p->local_inputs?DEVICE_CAMERA|DEVICE_MIC:doc->capture_allowed;
    p->capture_all=p->local_inputs?0:doc->capture_all;
#ifdef LILT_MEDIA_ISOLATED
    p->mse_allowed=g_str_has_prefix(doc->url,"file:///");
#ifdef LILT_TEST_NETWORK
    if(g_str_has_prefix(doc->url,"http://127.0.0.1:")||g_str_has_prefix(doc->url,"https://127.0.0.1:"))p->mse_allowed=1;
#endif
    if(p->mse_allowed&&!policy_url(doc,CSP_MEDIA,"blob:"))p->mse_allowed=0;
#endif
    /* The local lab presents a virtual filesystem root, not the user's
     * private paths. Network fixtures keep their actual URL and origin. */
    const char *address=doc->url;
    if(g_str_has_prefix(address,"file:///"))address="file:///index.html";
    if(!store_string(p->address,sizeof p->address,address))return FALSE;
    p->document_id=doc->origin.document_id;
    if(!p->document_id||!store_string(p->origin,sizeof p->origin,origin_string(&doc->origin)))return FALSE;
    if(g_str_has_prefix(doc->url,"file:///")&&doc->body&&!store_string(p->onload,sizeof p->onload,attr(doc->body,"onload")))return FALSE;
    if(!store_string(p->title,TITLE,doc->title)||!store_string(p->agent,sizeof p->agent,ua_current()))return FALSE;
    /* The parent prepares an immutable catalog. Module imports may only
     * resolve to known, approved module entries and preload resources. */
    for(guint i=0;i<doc->nodes->len;i++){
        Node *n=g_ptr_array_index(doc->nodes,i);
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
        /* Absence of a grant is not absence from the document. Only actual
         * HTML parser slots, never fabricated nodes or inert templates. */
        gboolean descriptor=!n->script&&tag(n,"script")&&n->raw_offset;
        if((!n->script&&!descriptor)||template_content(n))continue;
        if(descriptor&&n->script_url)return FALSE;
#else
        if(!n->script||template_content(n))continue;
#endif
        gboolean hint=tag(n,"link")&&!g_ascii_strcasecmp(attr(n,"rel"),"modulepreload");
        if(!hint&&!tag(n,"script"))continue;
        gboolean module=!g_ascii_strcasecmp(attr(n,"type"),"module");
        gboolean suppressed=!module&&field_has(n,"nomodule");
        /* Inactive parser scripts are still DOM nodes. Only retain an
         * explicitly opted-in local element and never catalog its source. */
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
        if(!descriptor&&suppressed&&(!p->local_inputs||hint||n->script_url||field_has(n,"src")))continue;
#else
        if(suppressed&&(!p->local_inputs||hint||n->script_url||field_has(n,"src")))continue;
#endif
        if(p->scripts>=SCRIPT_LIMIT)return FALSE;
        g_array_set_size(set->info,p->scripts+1);
        ProgramInfo *info=&g_array_index(set->info,ProgramInfo,p->scripts);
        info->order=i+1;info->parent=ORIGINAL_ROOT;
        if(!hint){
            info->bits=(field_has(n,"async")?PS_ASYNC:0)|(field_has(n,"defer")?PS_DEFER:0)|
                       (field_has(n,"nomodule")?PS_NOMODULE:0);
            struct {const char *key;unsigned mask;char *out;size_t cap;} fields[]={
                {"src",PS_SRC,info->source,sizeof info->source},
                {"type",PS_TYPE,info->type,sizeof info->type},
                {"crossorigin",PS_CROSSORIGIN,info->crossorigin,sizeof info->crossorigin},
                {"integrity",PS_INTEGRITY,info->integrity,sizeof info->integrity},
                {"id",PS_ID,info->id,sizeof info->id},
                {"class",PS_CLASS,info->classes,sizeof info->classes},
                {"fetchpriority",PS_PRIORITY,info->priority,sizeof info->priority},
                {"referrerpolicy",PS_REFERRER,info->referrer,sizeof info->referrer},
                {"charset",PS_CHARSET,info->charset,sizeof info->charset}
            };
            for(size_t k=0;k<G_N_ELEMENTS(fields);k++)if(field_has(n,fields[k].key)){
                if(!store_string(fields[k].out,fields[k].cap,attr(n,fields[k].key)))return FALSE;
                info->bits|=fields[k].mask;
            }
        }
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
        if(descriptor){
            unsigned k=p->scripts++;
            info->kind=SCRIPT_DESCRIPTOR;
            p->descriptor[k]=1;p->offsets[k+1]=p->offsets[k];
            continue;
        }
#endif
        gboolean async=field_has(n,"async")&&(n->script_url||module);
#ifdef LILT_OFFLINE_SURFACE
        if(!hint&&state_type(info->type))info->kind=SCRIPT_STATE;
        else
#endif
        if(suppressed)info->kind=SCRIPT_INERT;
        else if(hint)info->kind=MODULE_PRELOAD;
        else if(module)info->kind=async?MODULE_ASYNC:MODULE_ENTRY;
        else if(async)info->kind=CLASSIC_ASYNC;
        else if(n->script_url&&field_has(n,"defer"))info->kind=CLASSIC_DEFER;
        if(n->script_url&&!store_string(info->url,sizeof info->url,n->script_url))return FALSE;
        /* XML CDATA is handled in the parser. Never transform verified
         * external JavaScript, including leading whitespace or comments. */
        const char *code=suppressed?"":n->script;
        size_t at=p->offsets[p->scripts],len=strlen(code);
        if(len+1>PROGRAM-at)return FALSE;
        set->text[p->scripts++]=code;p->offsets[p->scripts]=(uint32_t)(at+len+1);
    }
    for(guint i=0;i<doc->nodes->len;i++){
        Node *n=g_ptr_array_index(doc->nodes,i);
        gboolean inert=template_content(n);
        if((n->text&&!inert&&!mixed_light(n->parent))||!n->parent||tag(n,"script")||tag(n,"meta"))continue;
        if(p->count>=WIRE_NODES)return FALSE;
        JNode *o=&p->nodes[p->count++];o->index=i;save_attributes(n,o);
        o->parent=ORIGINAL_ROOT;o->order=i+1;
        o->field=tag(n,"video")?0:native_control(n);
        if(o->field){
            const char *initial=field_value(n);
            if(initial&&strlen(initial)<sizeof o->initial)store_string(o->initial,sizeof o->initial,initial);
            o->checked=field_checked(n);
        }
        for(guint k=p->count-1;k>0;k--){
            if(g_ptr_array_index(doc->nodes,p->nodes[k-1].index)==n->parent){o->parent=k-1;break;}
        }
        if(!store_string(o->name,sizeof o->name,n->name)||
            !store_string(o->id,sizeof o->id,attr(n,"id"))||
            !store_string(o->classes,sizeof o->classes,attr(n,"class"))||
            !store_string(o->style,INLINE_CSS,attr(n,"style")))return FALSE;
        if(tag(n,"style")){
            if(!store_string(o->media,sizeof o->media,attr(n,"media")))return FALSE;
            if(n->script&&!store_string(o->text,TEXT,n->script))return FALSE;
        }
        /* A blueprint is copied into a new subtree later. Preserve all its
         * text sibling positions rather than coalescing across child tags. */
        if(n->text){if(!store_string(o->text,TEXT,n->text))return FALSE;continue;}
        if(inert||tag(n,"template")||mixed_light(n))continue;
        size_t len=0;
        for(Node *k=n->first;k;k=k->next)if(tag(k,"#text")){
            if(!store_string(o->text+len,TEXT-len,k->text))return FALSE;
            len+=strlen(k->text);
        }
    }
    for(unsigned i=0;i<p->scripts;i++){
        ProgramInfo *info=&g_array_index(set->info,ProgramInfo,i);
        Node *parent=((Node *)g_ptr_array_index(doc->nodes,info->order-1))->parent;
        for(unsigned j=0;j<p->count;j++){
            const JNode *node=p->nodes+j;
            if(node->order>=info->order)break;
            if(g_ptr_array_index(doc->nodes,node->index)==parent){info->parent=j;break;}
        }
    }
    return TRUE;
}
static void unlink_node(Node *n){
    if(!n->parent)return;
    if(n->prev)n->prev->next=n->next;else n->parent->first=n->next;
    if(n->next)n->next->prev=n->prev;else n->parent->last=n->prev;
    n->next=n->prev=n->parent=NULL;
}
static void append_node(Node *parent,Node *n){
    n->parent=parent;n->prev=parent->last;n->next=NULL;
    if(n->prev)n->prev->next=n;else parent->first=n;
    parent->last=n;
}
/* A prepared node may stay alive in its template, in a detached subtree
 * or inside a separate document. An app click is allowed only on the
 * currently published tree; recompute this after every committed frame. */
static gboolean live_control(Document *doc,Node *n){
    if(!n||!native_control(n)||template_content(n))return FALSE;
    const Node *top=n;
    while(top->parent)top=top->parent;
    return top==doc->root;
}
static gboolean allowed_name(const char *s){
    if(!strcmp(s,"#text")||custom_name(s))return TRUE;
    static const char *names[]={"a","article","aside","b","blockquote","br","button","code","dd","div","dl","dt","em",
        "footer","h1","h2","h3","h4","h5","h6","header","hr","i","li","main","nav","ol","p","pre","section",
        "style","small","span","strong","template","slot","sub","sup","table","tbody","td","th","tr","u","ul","video",NULL};
    for(int i=0;names[i];i++)if(!strcmp(s,names[i]))return TRUE;
    return FALSE;
}
static gboolean apply_page(Document *doc,const ScriptPage *page,const ScriptPage *result,Node **published,GBytes *video,GBytes *audio){
#ifdef LILT_ENTRY_FRAME
    trial_metrics->commit_stage=1;
#endif
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
    if(page->scripts!=result->scripts||memcmp(page->offsets,result->offsets,sizeof page->offsets)||
       memcmp(page->descriptor,result->descriptor,sizeof page->descriptor))return FALSE;
#endif
    if(result->document_id!=doc->origin.document_id||!result->document_id||
       !valid(result->address,sizeof result->address)||
       strcmp(result->address,g_str_has_prefix(doc->url,"file:///")?"file:///index.html":doc->url)||
       !valid(result->origin,sizeof result->origin)||strcmp(result->origin,origin_string(&doc->origin)))return FALSE;
    if(result->hidden>1||result->visibility_listener>1||result->resize_listener>1||
       !viewport_valid(result->viewport)||result->layout_watch>BOX_FLAGS||
       ((result->layout_watch&BOX_INITIAL)&&!(result->layout_watch&(BOX_RESIZE|BOX_INTERSECTION)))||
       result->faults>SCRIPT_ERRORS||
       result->faults<page->faults)return FALSE;
    if(result->abi!=SCRIPT_ABI||result->timer_ms>SCRIPT_MAX_WAIT||result->count<page->count||result->count>WIRE_NODES||!valid(result->title,TITLE))return FALSE;
#ifdef LILT_ENTRY_FRAME
    trial_metrics->commit_stage=2;
#endif
    if(result->log.count>SCRIPT_LINES)return FALSE;
    for(guint i=0;i<result->log.count;i++){
        const char *line=result->log.lines[i];
        if(!valid(line,SCRIPT_WIDTH)||strpbrk(line,"\n\r\t"))return FALSE;
    }
#ifdef LILT_ENTRY_FRAME
    trial_metrics->commit_stage=3;
#endif
    gboolean prefix=result->prefix_bytes||result->audio_bytes;
    if(result->capture_allowed!=page->capture_allowed||result->capture_all!=page->capture_all||
       result->local_inputs!=page->local_inputs||result->local_inline!=page->local_inline||
       result->mse_allowed!=page->mse_allowed||result->progressive!=page->progressive||
       !!video!=!!result->clip.bytes||
       !!audio!=!!result->audio.bytes||(audio&&(!video||g_bytes_get_size(audio)!=(prefix?result->audio_bytes:result->audio.bytes))))return FALSE;
    Node *buffered=NULL;
    if(video){
        guint size=prefix?result->prefix_bytes:result->clip.bytes;
        if(!page->mse_allowed||doc->buffered_clip||g_bytes_get_size(video)!=size||
           result->clip.node>=result->count)return FALSE;
    }
    Node *nodes[NODES]={NULL};
    guint order[NODES]={0},pending=0;
    gboolean moved[NODES]={FALSE},reorder[NODES]={FALSE};
    size_t bytes=doc->text_bytes;
    /* Treat even successful worker output as untrusted. Validate the complete
     * graph, lengths and immutable identities before applying any mutation. */
    for(guint i=0;i<result->count;i++){
        const JNode *n=&result->nodes[i],*before=&page->nodes[i];
#ifdef LILT_ENTRY_FRAME
        trial_metrics->commit_stage=4;
#endif
        if(!valid(n->name,sizeof n->name)||!valid(n->id,sizeof n->id)||!valid(n->text,TEXT)||
           !valid(n->style,INLINE_CSS)||!valid(n->classes,sizeof n->classes)||!valid(n->media,sizeof n->media))return FALSE;
        for(guint k=0;k<EXTRA_ATTRS;k++){
#ifdef LILT_ENTRY_FRAME
            trial_metrics->commit_stage=5;
#endif
            const JAttr *a=&n->attrs[k];
            if(!valid(a->name,sizeof a->name)||!valid(a->value,sizeof a->value)||
               ((*a->name||a->present)&&!script_presentation(n->name,a->name)&&
                (i>=page->count||memcmp(a,&before->attrs[k],sizeof *a))))return FALSE;
        }
#ifdef LILT_ENTRY_FRAME
        trial_metrics->commit_stage=6;
#endif
        if(n->virtual_frame&&(strcmp(n->name,"video")||n->virtual_frame>SOURCE_BLACK||
           !(doc->synthetic_sources&SOURCE_VIDEO)||
           (n->virtual_frame==SOURCE_BLUE&&!(doc->synthetic_sources&SOURCE_BLUE))))return FALSE;
        if(i<page->count){
#ifdef LILT_ENTRY_FRAME
            trial_metrics->commit_stage=7;
#endif
            if(n->index!=before->index||strcmp(before->name,n->name)||n->field!=before->field||
                n->checked!=before->checked||memcmp(n->initial,before->initial,sizeof n->initial))return FALSE;
            if(!published[i])return FALSE;
            nodes[i]=published[i];
        }else{
#ifdef LILT_ENTRY_FRAME
            trial_metrics->commit_stage=8;
#endif
            if(n->index!=ORIGINAL_ROOT||!allowed_name(n->name)||n->checked||*n->initial)return FALSE;
            if(n->field!=(!strcmp(n->name,"button")?SCRIPT_CLICK:0))return FALSE;
        }
#ifdef LILT_ENTRY_FRAME
        trial_metrics->commit_stage=9;
#endif
        if(i>=page->count||strcmp(n->text,before->text))bytes+=strlen(n->text);
        if(bytes>LILT_MAX_TEXT)return FALSE;
        if(n->parent==ORIGINAL_ROOT&&(i>=page->count||before->parent!=ORIGINAL_ROOT))return FALSE;
#ifdef LILT_ENTRY_FRAME
        trial_metrics->commit_stage=10;
#endif
        guint cursor=i,depth=0;
        while(cursor!=ORIGINAL_ROOT&&cursor!=DETACHED){
            if(cursor>=result->count||++depth>LILT_MAX_DEPTH)return FALSE;
            cursor=result->nodes[cursor].parent;
        }
        if(video&&i==result->clip.node){
            /* A newly created node has no native identity until commit. Validate
             * its complete ancestry first. Later appends stay pinned to the
             * same host-owned video and may never target a capture preview. */
            if(cursor!=ORIGINAL_ROOT||strcmp(n->name,"video")||n->virtual_frame)return FALSE;
            buffered=nodes[i];
            if((buffered&&!tag(buffered,"video"))||
               (doc->buffered_video&&doc->buffered_video!=buffered))return FALSE;
        }
        if(n->parent<result->count&&!strcmp(result->nodes[n->parent].name,"#text"))return FALSE;
        if(i>=page->count||n->parent!=before->parent||n->order!=before->order){
            moved[i]=TRUE;
            if(n->parent<result->count)reorder[n->parent]=TRUE;
        }
    }
    /* A formerly missing earlier sibling may become assigned in front of
     * an existing one. Reinsert all published children of a touched parent,
     * not just those with changed parent IDs or order values. */
    for(guint i=0;i<result->count;i++){
        const JNode *n=&result->nodes[i];
        if(moved[i]||(n->parent<result->count&&reorder[n->parent])){
            guint at=pending;
            while(at>0&&result->nodes[order[at-1]].order>n->order){order[at]=order[at-1];at--;}
            order[at]=i;pending++;
        }
    }
#ifdef LILT_ENTRY_FRAME
    trial_metrics->commit_stage=11;
#endif
    if(doc->nodes->len+result->count*2>LILT_MAX_NODES)return FALSE;
    if(video&&(prefix||doc->feed)){
        int muxed=0,kind=lilt_mse_track_kind(result->clip.mime,&muxed);
        if(!page->progressive||kind<=0||(!muxed!=!!audio))return FALSE;
        if(!doc->feed){
            doc->feed=feed_new((guint)kind,result->clip.mime);
            if(!doc->feed)return FALSE;
            if(audio)doc->feed->audio=feed_new((guint)kind,result->audio.mime);
        }else if(doc->buffered_video!=buffered||doc->feed->family!=(unsigned)kind||
                 strcmp(doc->feed->mime,result->clip.mime))return FALSE;
        LiltFeed *q=doc->feed;
        if(!!audio!=!!q->audio||(audio&&strcmp(q->audio->mime,result->audio.mime))||
           !feed_apply(q,video,result->prefix_offset,!prefix)||
           (audio&&!feed_apply(q->audio,audio,result->audio_offset,!prefix))){
            q->failed=TRUE;return FALSE;
        }
    }
    for(guint i=0;i<result->count;i++){
        const JNode *before=&page->nodes[i],*changed=&result->nodes[i];Node *target=nodes[i];
        if(!target){
            nodes[i]=target=g_new0(Node,1);target->name=g_strdup(changed->name);g_ptr_array_add(doc->nodes,target);
            if(tag(target,"button"))set_attr(target,"type","button");
        }
        published[i]=target;target->virtual_frame=changed->virtual_frame;
        if(tag(target,"#text")){
            if(!target->text||strcmp(target->text,changed->text)){g_free(target->text);target->text=g_strdup(changed->text);}
            continue;
        }
        if(strcmp(before->text,changed->text)){
            /* This field represents only the parent's packed text, not all
             * descendants. A CharacterData edit must not drop neighboring
             * elements or distinct text nodes that carry their own wire id. */
            for(Node *leaf=target->first,*next;leaf;leaf=next){
                next=leaf->next;
                if(!tag(leaf,"#text"))continue;
                guint j=0;while(j<page->count&&published[j]!=leaf)j++;
                if(j==page->count)unlink_node(leaf);
            }
            if(*changed->text){
                Node *leaf=g_new0(Node,1);leaf->name=g_strdup("#text");leaf->text=g_strdup(changed->text);
                leaf->parent=target;leaf->next=target->first;
                if(leaf->next)leaf->next->prev=leaf;else target->last=leaf;
                target->first=leaf;g_ptr_array_add(doc->nodes,leaf);
            }
        }
        for(guint k=0;k<EXTRA_ATTRS;k++){
            const JAttr *a=&changed->attrs[k];
            if(!*a->name||!script_presentation(changed->name,a->name))continue;
            if(a->present)set_attr(target,a->name,a->value);
            else if(target->attr)g_hash_table_remove(target->attr,a->name);
        }
        const char *was[]={before->id,before->classes,before->style,before->media};
        const char *now[]={changed->id,changed->classes,changed->style,changed->media};
        for(int k=0;k<4;k++){
            if(k==3&&!tag(target,"style"))continue;
            if(changed->present&(1u<<k)){
                if(!(before->present&(1u<<k))||strcmp(was[k],now[k]))set_attr(target,script_names[k],now[k]);
            }else if((before->present&(1u<<k))&&target->attr)g_hash_table_remove(target->attr,script_names[k]);
        }
    }
    for(guint k=0;k<pending;k++)unlink_node(nodes[order[k]]);
    for(guint k=0;k<pending;k++){
        guint i=order[k],parent=result->nodes[i].parent;
        if(parent<result->count)append_node(nodes[parent],nodes[i]);
    }
    for(guint i=0;i<result->count;i++){
        Node *style=nodes[i];if(!tag(style,"style")||!style->parent||template_content(style))continue;
        if(i<page->count){
            if(!strcmp(page->nodes[i].text,result->nodes[i].text))continue;
            for(guint k=0;k<doc->rules->len;k++){
                Rule *old=g_ptr_array_index(doc->rules,k);if(old->owner==style)old->expired=TRUE;
            }
        }
        Node *top=style;while(top->parent)top=top->parent;
        if(top!=doc->root)continue;
        GString *css=g_string_new(NULL);
        for(Node *k=style->first;k&&css->len<16384;k=k->next)if(k->text)g_string_append(css,k->text);
        if(css->len<=16384)add_sheet(doc,style,css->str);
        g_string_free(css,TRUE);
    }
    if(video){
        doc->buffered_video=nodes[result->clip.node];
        if(!prefix)doc->buffered_clip=g_bytes_ref(video);
        if(audio&&!prefix)doc->buffered_audio=g_bytes_ref(audio);
        if(!doc->buffered_type)doc->buffered_type=g_strdup(lilt_mse_type_kind(result->clip.mime)==1?"video/mp4":"video/webm");
    }
    doc->text_bytes=bytes;
    doc->script_errors=result->faults;doc->log=result->log;
    g_free(doc->title);doc->title=g_strdup(result->title);return TRUE;
}
/* One optional local event worker per active, opted-in document. No process
 * ever serves two navigations. Only GTK's main loop applies validated frames;
 * I/O tasks hold the subprocess, not pointers into a document being freed. */
struct ScriptSession {
    GSubprocess *proc;
    ScriptPage *before;
    Node *published[NODES];
    ScriptBox *boxes;
    guint box_count;
    double scroll;
    guint sequence;
    gboolean has_controls;
};
typedef struct {
    ScriptAction action;
    ScriptBox *boxes;
    ScriptPage *frame;
    GBytes *video,*audio;
} ClickState;
/* One monotonic deadline for a whole turn, including the initial handshake,
 * every broker transaction, IPC, clip delivery and one-shot process exit.
 * It must work from the CLI with no GTK main context being dispatched. */
typedef struct { ResourceBudget budget; gulong stop; } ScriptTurn;
static void expire(GCancellable *sender,gpointer proc){
    (void)sender;g_subprocess_force_exit(G_SUBPROCESS(proc));
}
static GCancellable *turn_begin(ScriptTurn *turn,GSubprocess *proc,GCancellable *parent,guint ms){
    budget_start(&turn->budget,parent,ms*G_TIME_SPAN_MILLISECOND,1,1);
    turn->stop=g_cancellable_connect(turn->budget.cancel,G_CALLBACK(expire),proc,NULL);
    return turn->budget.cancel;
}
static gboolean turn_end(ScriptTurn *turn,GSubprocess *proc,gboolean ok){
    if(turn->stop)g_cancellable_disconnect(turn->budget.cancel,turn->stop);
    if(!budget_finish(&turn->budget))ok=FALSE;
    if(!ok)g_subprocess_force_exit(proc);
    return ok;
}
static gboolean worker_ready(GSubprocess *proc,gboolean interactive,GCancellable *cancel){
    ScriptReady hello={0};gsize n=0;
    return g_input_stream_read_all(g_subprocess_get_stdout_pipe(proc),&hello,sizeof hello,&n,cancel,NULL)
        &&n==sizeof hello&&ready_match(&hello,interactive);
}
#ifdef LILT_TEST_NETWORK
#include "tests/trial_lease.h"
static gboolean pump_fixture(guint64 document_id,guint step,GSubprocess *proc,GCancellable *cancel){
    TrialLease *lease=g_object_get_data(G_OBJECT(proc),TRIAL_LEASE);
    if(!lease||lease->origin.document_id!=document_id||lease->next_step!=step)return FALSE;
    GInputStream *in=g_subprocess_get_stdout_pipe(proc);unsigned before=lease->requests;
    for(guint id=before+1;id<=TRIAL_ALL+1;id++){
        gsize got=0;TrialQuery q;
        if(!g_input_stream_read_all(in,&q,sizeof q,&got,cancel,NULL)||got!=sizeof q||
            q.abi!=SCRIPT_ABI||q.id!=id||q.step!=step||q.document_id!=document_id||
            !memchr(q.target,0,sizeof q.target)||!memchr(q.integrity,0,sizeof q.integrity))return FALSE;
        if(q.kind!=TRIAL_RANGE&&(q.first||q.last))return FALSE;
        if(q.kind==TRIAL_END){
            if(step&&before!=lease->requests)g_print("Event broker: action %u, %u replies\n",step,lease->requests-before);
            lease->next_step++;return TRUE;
        }
        if(id>TRIAL_ALL)return FALSE;
        lease->requests=id;
        TrialResult response={.abi=SCRIPT_ABI,.document_id=document_id,.id=id,.step=step,.kind=q.kind};
        if(q.kind==TRIAL_SCRIPT){
            if(q.cors||++lease->programs>TRIAL_PROGRAMS)return FALSE;
            g_autoptr(GBytes) program=trial_classic(lease,&q,&response,cancel);
            if(!write_pipe(proc,&response,offsetof(TrialResult,data),cancel))return FALSE;
            if(program&&!write_pipe(proc,g_bytes_get_data(program,NULL),g_bytes_get_size(program),cancel))return FALSE;
        }else{
            if(q.cors>1||*q.integrity)return FALSE;
            if(q.kind==TRIAL_RANGE){
                if(!trial_range_ok(q.first,q.last)||++lease->ranges>TRIAL_RANGES)return FALSE;
            }else if(q.kind!=TRIAL_GET||++lease->gets>TRIAL_OPERATIONS)return FALSE;
            trial_answer(lease,&q,&response,cancel);
            if(!write_pipe(proc,&response,offsetof(TrialResult,data)+response.bytes,cancel))return FALSE;
        }
    }
    return FALSE;
}
#endif
/* Only this dedicated, bounded byte stream may accompany a worker frame.
 * Reparse the declared chunks before attaching data to a validated node.
 * The decoder is not created here. An explicit play action is required. */
static gboolean receive_track(GInputStream *in,const ScriptClip *m,const char *container,GBytes **out,GCancellable *cancel){
    if(!m->bytes||!m->count||m->count>SCRIPT_CLIP_PARTS||m->bytes>SCRIPT_CLIP_MAX||!container)return FALSE;
    guint total=0;
    for(guint i=0;i<m->count;i++){
        if(!m->pieces[i]||m->pieces[i]>m->bytes-total)return FALSE;
        total+=m->pieces[i];
    }
    if(total!=m->bytes)return FALSE;
    LiltMse *parser=lilt_mse_new(container,NULL);if(!parser)return FALSE;
    guint8 chunk[16384];gboolean ok=TRUE;
    for(guint i=0;ok&&i<m->count;i++){
        guint left=m->pieces[i];
        while(left){
            gsize n=MIN(sizeof chunk,left),got=0;
            if(!g_input_stream_read_all(in,chunk,n,&got,cancel,NULL)||n!=got||
               !lilt_mse_append(parser,chunk,n,NULL)){ok=FALSE;break;}
            left-=(guint)n;
        }
    }
    if(ok)*out=lilt_mse_end(parser,NULL);
    lilt_mse_free(parser);return ok&&*out!=NULL;
}
static gboolean receive_delta(GInputStream *in,const ScriptClip *h,guint offset,guint size,GBytes **out,GCancellable *cancel){
    if(!h->count||offset>h->bytes||size!=h->bytes-offset)return FALSE;
    guint total=0;
    for(guint i=0;i<h->count;i++){
        if(!h->pieces[i]||h->pieces[i]>h->bytes-total)return FALSE;
        total+=h->pieces[i];
    }
    if(total!=h->bytes)return FALSE;
    if(!size){*out=g_bytes_new(NULL,0);return TRUE;}
    guint8 *part=g_try_malloc(size);gsize got=0;
    if(!part)return FALSE;
    if(!g_input_stream_read_all(in,part,size,&got,cancel,NULL)||got!=size){g_free(part);return FALSE;}
    *out=g_bytes_new_take(part,got);return TRUE;
}
static gboolean receive_clips(GInputStream *in,const ScriptPage *frame,GBytes **video,GBytes **audio,GCancellable *cancel){
    const ScriptClip *v=&frame->clip,*a=&frame->audio;
    gboolean prefix=frame->prefix_bytes||frame->audio_bytes;
    if(frame->progressive>1||(!prefix&&(frame->prefix_offset||frame->audio_offset))||
       (!a->bytes&&(frame->audio_bytes||frame->audio_offset)))return FALSE;
    if(!v->bytes)return !v->count&&!a->bytes&&!a->count&&!prefix;
    if(!frame->mse_allowed||v->node>=frame->count||
       !valid(v->mime,sizeof v->mime)||!valid(a->mime,sizeof a->mime)||
       v->bytes>SCRIPT_CLIP_MAX||a->bytes>SCRIPT_CLIP_MAX-v->bytes||
       v->count>SCRIPT_CLIP_PARTS||a->count>SCRIPT_CLIP_PARTS-v->count)return FALSE;
    int muxed=0,kind=lilt_mse_track_kind(v->mime,&muxed);
    if(kind<1||(!a->bytes&&a->count))return FALSE;
    if(a->bytes&&(muxed||a->node!=v->node||lilt_mse_track_kind(a->mime,NULL)!=-kind))return FALSE;
    if(prefix){
        if(!frame->progressive||(!muxed!=!!a->bytes))return FALSE;
        return receive_delta(in,v,frame->prefix_offset,frame->prefix_bytes,video,cancel)&&
            (!a->bytes||receive_delta(in,a,frame->audio_offset,frame->audio_bytes,audio,cancel));
    }
    const char *container=lilt_mse_container(kind);
    return receive_track(in,v,container,video,cancel)&&
        (!a->bytes||receive_track(in,a,container,audio,cancel));
}
static gboolean send_document(GSubprocess *proc,ScriptPage *p,const ProgramSet *set,GCancellable *cancel){
#ifdef LILT_TEST_NETWORK
    if(set->info->len!=p->scripts||p->scripts>SCRIPT_LIMIT)return FALSE;
    for(unsigned i=0;i<p->scripts;i++){
        const ProgramInfo *info=&g_array_index(set->info,ProgramInfo,i);
        if(!program_valid(info,p->count,i?g_array_index(set->info,ProgramInfo,i-1).order:0)||
           p->descriptor[i]!=(info->kind==SCRIPT_DESCRIPTOR)||
           p->descriptor[i]!=(set->text[i]==NULL))return FALSE;
    }
#endif
    if(set->info->len!=p->scripts||!wire_seal(p,FRAME_DOCUMENT,0)||
       !write_pipe(proc,p,SCRIPT_HEADER+p->count*sizeof(JNode),cancel))return FALSE;
    for(unsigned i=0;i<p->scripts;i++){
#ifdef LILT_TEST_NETWORK
        if(p->descriptor[i])continue;
#endif
        gsize n=p->offsets[i+1]-p->offsets[i];
        if(!write_pipe(proc,set->text[i],n,cancel))return FALSE;
    }
    return !p->scripts||write_pipe(proc,set->info->data,p->scripts*sizeof(ProgramInfo),cancel);
}
static gboolean receive(GSubprocess *proc,ScriptPage *frame,guint64 doc,guint seq,
                        gboolean interactive,GCancellable *cancel,GBytes **video,GBytes **audio){
    GInputStream *in=g_subprocess_get_stdout_pipe(proc);
    gsize got=0,n=SCRIPT_HEADER;
    if(!g_input_stream_read_all(in,frame,n,&got,cancel,NULL)||got!=n)return FALSE;
    if(!wire_identify(frame,seq?FRAME_ACTION:FRAME_INITIAL,doc,seq))return FALSE;
    n=frame->count*sizeof(JNode);got=0;
    if(n&&(!g_input_stream_read_all(in,frame->nodes,n,&got,cancel,NULL)||got!=n))return FALSE;
    if(!receive_clips(in,frame,video,audio,cancel))return FALSE;
    if(interactive)return TRUE;
    guint8 unexpected;
    return g_input_stream_read(in,&unexpected,1,cancel,NULL)==0;
}
static void click_free(gpointer data){
    ClickState *s=data;g_clear_pointer(&s->video,g_bytes_unref);g_clear_pointer(&s->audio,g_bytes_unref);
    g_free(s->boxes);g_free(s->frame);g_free(s);
}
static void send_click(GTask *task,gpointer source,gpointer data,GCancellable *cancel){
    ClickState *s=data;GSubprocess *proc=G_SUBPROCESS(source);
    ScriptTurn turn;cancel=turn_begin(&turn,proc,cancel,1500);
    gboolean ok=write_pipe(proc,&s->action,sizeof s->action,cancel);
    if(ok&&s->action.boxes)ok=write_pipe(proc,s->boxes,s->action.boxes*sizeof(ScriptBox),cancel);
#ifdef LILT_TEST_NETWORK
    if(ok)ok=pump_fixture(s->action.document_id,s->action.sequence,proc,cancel);
#endif
    if(ok)ok=receive(proc,s->frame,s->action.document_id,s->action.sequence,TRUE,cancel,&s->video,&s->audio);
    g_task_return_boolean(task,turn_end(&turn,proc,ok));
}
/* Borrowed; the async waiter retains its own ref. */
GSubprocess *scripts_worker(const Document *d){
    return d&&d->session?d->session->proc:NULL;
}
void scripts_close(Document *d){
    if(!d||!d->session)return;
    if(d->feed&&!d->feed->finished)d->feed->failed=TRUE;
    ScriptSession *s=g_steal_pointer(&d->session);
    for(guint i=0;i<s->before->count;i++){
        s->published[i]->scriptable=FALSE;s->published[i]->virtual_frame=0;
    }
    d->synthetic_sources=0;
    g_subprocess_force_exit(s->proc);g_object_unref(s->proc);
    g_free(s->before);g_free(s->boxes);g_free(s);
}
gboolean scripts_need_resize(const Document *d){
    if(!d||!d->session||d->script_hidden)return FALSE;
    MediaViewport current=document_viewport(d);
    const ScriptSession *s=d->session;
    if(!viewport_valid(current))return FALSE;
    if(!viewport_same(current,s->before->viewport))return TRUE;
    guint flags=s->before->layout_watch;
    if(!flags)return FALSE;
    if(flags&BOX_INITIAL)return TRUE;
    if((flags&(BOX_INTERSECTION|BOX_SCROLL|BOX_METRICS))&&s->scroll!=d->scroll_y)return TRUE;
    if(!(flags&(BOX_INTERSECTION|BOX_RESIZE|BOX_METRICS)))return FALSE;
    if(s->box_count!=s->before->count)return TRUE;
    for(guint i=0;i<s->box_count;i++){
        ScriptBox b=layout_of(s->published[i]);if(memcmp(&s->boxes[i],&b,sizeof b))return TRUE;
    }
    return FALSE;
}
guint scripts_wait_ms(const Document *d){
    return d&&d->session?d->session->before->timer_ms:0;
}
static gboolean scripts_send(Document *d,Node *which,unsigned event,const char *value,
                             const ScriptPlayback *playback,GCancellable *cancel,GAsyncReadyCallback cb,gpointer data){
    ScriptSession *s=d?d->session:NULL;
    if((event==SCRIPT_PLAYBACK)!=!!playback||(playback&&(value||!s||!s->before->mse_allowed)))return FALSE;
    if(!s||s->sequence>=SCRIPT_ACTIONS||(!s->before->local_inputs&&d->synthetic_sources))return FALSE;
    guint at=UINT32_MAX;unsigned native=0;
    if(event==SCRIPT_RESIZE){
        if(which||value||!scripts_need_resize(d))return FALSE;
    }else if(event==SCRIPT_HIDE||event==SCRIPT_SHOW){
        if(which||value||(event==SCRIPT_HIDE)==!!d->script_hidden)return FALSE;
    }else if(event==SCRIPT_TIMER||event==SCRIPT_SOURCES){
        if(which||value||(event==SCRIPT_TIMER&&(d->script_hidden||!s->before->timer_ms)))return FALSE;
    }else{
        if(!which||!which->scriptable||!live_control(d,which))return FALSE;
        at=0;while(at<s->before->count&&s->published[at]!=which)at++;
        if(at==s->before->count)return FALSE;
        native=native_control(which);
        if(!native||!(native==event||(native==SCRIPT_INPUT&&event==SCRIPT_CHANGE)||
                       (native==SCRIPT_CHECK&&event==SCRIPT_UNCHECK)))return FALSE;
    }
    if(value&&(strlen(value)>=SCRIPT_VALUE||!g_utf8_validate(value,-1,NULL)))return FALSE;
    GTask *task=g_task_new(s->proc,cancel,cb,data);
    ClickState *click=g_new0(ClickState,1);
    click->action=(ScriptAction){.document_id=d->origin.document_id,.abi=SCRIPT_ABI,.sequence=++s->sequence,.target=at,.event=event,
        .sources=d->synthetic_sources,.viewport=event==SCRIPT_RESIZE?document_viewport(d):s->before->viewport};
    if(event==SCRIPT_RESIZE){
        click->action.boxes=s->before->count;
        click->action.scroll=d->scroll_y;
        click->boxes=g_new(ScriptBox,click->action.boxes);
        for(guint i=0;i<click->action.boxes;i++)click->boxes[i]=layout_of(s->published[i]);
    }
    if(playback)click->action.playback=*playback;
    if(value&&native!=SCRIPT_CLICK)store_string(click->action.value,SCRIPT_VALUE,value);
    click->frame=g_new0(ScriptPage,1);
    g_task_set_task_data(task,click,click_free);g_task_run_in_thread(task,send_click);g_object_unref(task);
    return TRUE;
}
gboolean scripts_control(Document *d,Node *which,unsigned event,const char *value,
                         GCancellable *cancel,GAsyncReadyCallback cb,gpointer data){
    return scripts_send(d,which,event,value,NULL,cancel,cb,data);
}
gboolean scripts_playback(Document *d,Node *video,const ScriptPlayback *state,
                          GCancellable *cancel,GAsyncReadyCallback cb,gpointer data){
    return scripts_send(d,video,SCRIPT_PLAYBACK,NULL,state,cancel,cb,data);
}
gboolean scripts_finish(Document *d,GAsyncResult *res){
    ScriptSession *s=d?d->session:NULL;
    if(!s||!g_task_is_valid(res,s->proc))return FALSE;
    ClickState *click=g_task_get_task_data(G_TASK(res));
    unsigned request=click->frame->media_action;
    gint64 seek=click->frame->media_seek_us;
    guint hidden=click->action.event==SCRIPT_HIDE?1:click->action.event==SCRIPT_SHOW?0:!!d->script_hidden;
    if((request==MEDIA_SEEK?(!d->feed||seek<0||seek>60000000):seek!=0)||
       request>MEDIA_SEEK||(request&&(!s->before->mse_allowed||(!d->buffered_clip&&!d->feed)||!d->buffered_video))||
       (request==MEDIA_START&&click->action.event!=SCRIPT_CLICK)||
       s->sequence!=click->action.sequence||!g_task_propagate_boolean(G_TASK(res),NULL)||
       !viewport_same(click->frame->viewport,click->action.viewport)||
       click->frame->hidden!=hidden||!apply_page(d,s->before,click->frame,s->published,click->video,click->audio)){
        scripts_close(d);return FALSE;
    }
    if(click->action.event==SCRIPT_RESIZE){
        g_free(s->boxes);s->boxes=g_steal_pointer(&click->boxes);
        s->box_count=click->action.boxes;s->scroll=click->action.scroll;
    }
    s->has_controls=FALSE;
    for(guint i=0;i<click->frame->count;i++){
        Node *node=s->published[i];
        node->scriptable=live_control(d,node);
        if(node->scriptable)s->has_controls=TRUE;
    }
    d->script_hidden=(gboolean)hidden;d->media_action=request;d->media_seek_us=seek;
    g_free(s->before);s->before=g_steal_pointer(&click->frame);
    d->action_limit=s->sequence>=SCRIPT_ACTIONS;
    if(d->action_limit||(!s->has_controls&&!s->before->timer_ms&&!s->before->visibility_listener&&!s->before->resize_listener&&
                        !(s->before->layout_watch&BOX_OBSERVED)))scripts_close(d);
    return TRUE;
}
static void run_isolated(Document *doc,GCancellable *cancel,gboolean gui){
    ScriptPage *p=g_new0(ScriptPage,1);
    g_autoptr(GArray) programs=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=programs};
    if(!collect_page(doc,p,&set)){doc->script_status=-1;g_free(p);return;}
    int active=0;
    for(unsigned i=0;i<p->scripts;i++)active+=g_array_index(programs,ProgramInfo,i).kind<MODULE_PRELOAD;
    if(!active&&!*p->onload){g_free(p);return;}
    doc->script_status=-1;
#ifdef LILT_MEDIA_ISOLATED
    p->progressive=gui&&p->mse_allowed;
#endif
    save_geometry(doc,p);
    Node *published[NODES]={0};gboolean interactive=gui,has_controls=FALSE;
    for(guint i=0;i<p->count;i++){
        published[i]=g_ptr_array_index(doc->nodes,p->nodes[i].index);
    }
#ifdef LILT_TEST_NETWORK
    const char *worker_name="lilt-js-trial";
#else
    const char *worker_name=engine_worker(engine_current());
    if(!worker_name){g_free(p);return;}
#endif
    GSubprocess *proc=local_worker(worker_name,interactive?"--local-events":NULL);
    if(!proc){g_free(p);return;}
    ScriptPage *result=g_new0(ScriptPage,1);
    ScriptTurn turn;cancel=turn_begin(&turn,proc,cancel,2500);
    gboolean ok=worker_ready(proc,interactive,cancel)&&send_document(proc,p,&set,cancel);
#ifdef LILT_TEST_NETWORK
    if(ok)ok=trial_bind(doc,proc)&&pump_fixture(doc->origin.document_id,0,proc,cancel);
#endif
    if(!interactive)g_output_stream_close(g_subprocess_get_stdin_pipe(proc),NULL,NULL);
    g_autoptr(GBytes) video=NULL,audio=NULL;
    if(ok)ok=receive(proc,result,p->document_id,0,interactive,cancel,&video,&audio);
    if(ok&&!interactive)ok=g_subprocess_wait_check(proc,cancel,NULL);
    ok=turn_end(&turn,proc,ok);
    if(ok&&viewport_same(result->viewport,p->viewport)&&result->hidden==p->hidden&&!result->media_action&&!result->media_seek_us&&apply_page(doc,p,result,published,video,audio)){
        doc->script_status=active+!!*p->onload;
        has_controls=FALSE;
        if(gui)for(guint i=0;i<result->count;i++)
            if(live_control(doc,published[i]))has_controls=TRUE;
        if(interactive&&(has_controls||result->timer_ms||result->visibility_listener||result->resize_listener||
                         (result->layout_watch&BOX_OBSERVED))){
            ScriptSession *s=doc->session=g_new0(ScriptSession,1);
            s->has_controls=has_controls;
            s->proc=g_object_ref(proc);s->before=g_steal_pointer(&result);
            memcpy(s->published,published,sizeof published);
            for(guint i=0;i<s->before->count;i++)s->published[i]->scriptable=live_control(doc,s->published[i]);
        }else if(interactive)g_subprocess_force_exit(proc);
    }else if(interactive)g_subprocess_force_exit(proc);
    g_free(result);g_object_unref(proc);g_free(p);
}
static void run_with_mode(Document *doc,GCancellable *cancel,gboolean gui){
    if(!enable_local_scripts||!g_str_has_prefix(doc->url,"file:///"))return;
    run_isolated(doc,cancel,gui);
}
void run_scripts(Document *doc,GCancellable *cancel){run_with_mode(doc,cancel,FALSE);}
void run_gui_scripts(Document *doc,GCancellable *cancel){run_with_mode(doc,cancel,TRUE);}
#ifdef LILT_TEST_NETWORK
/* Defined only in the private test binary. A separate host loader already
 * checked the exact ephemeral origin, headers, MIME, redirects and integrity. */
void run_fixture_scripts(Document *doc,gboolean gui,GCancellable *cancel){
    const char *site=origin_string(&doc->origin);
    if(!(g_str_has_prefix(site,"http://127.0.0.1:")||g_str_has_prefix(site,"https://127.0.0.1:"))||
       !origin_allows(&doc->origin,doc->url))return;
    /* A fully denied or canceled batch creates no script worker. */
    for(guint i=0;i<doc->nodes->len;i++){
        Node *n=g_ptr_array_index(doc->nodes,i);
        if(n->script&&tag(n,"script")&&!template_content(n)){
            run_isolated(doc,cancel,gui);
            return;
        }
    }
}
#endif
