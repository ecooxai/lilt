/* Isolated JS process. Never expose OS or host-runtime modules.
 * The parent only submits explicitly enabled local-script pages. */
#define _GNU_SOURCE
#include "script_wire.h"
#ifdef LILT_V8
#include "v8/runtime.h"
#else
#include "quickjs.h"
static inline int vm_same_object(JSValueConst a,JSValueConst b){
    return JS_IsObject(a)&&JS_IsObject(b)&&JS_VALUE_GET_PTR(a)==JS_VALUE_GET_PTR(b);
}
#endif
#include <errno.h>
#include <ctype.h>
#include <math.h>
#include "worker_runtime.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static ScriptPage page;
/* These buffers live in the worker realm only. Their checked lengths are
 * covered by the address-space ceiling even though the VM heap is separate. */
static char *source_bytes;
#ifdef LILT_OFFLINE_SURFACE
/* Large initial script data is held by the already bounded parser buffer,
 * never by a fixed-size text field. Nothing is serialized to a viewer. */
static const char *state_text[NODES];
#endif
static ProgramInfo *program_info;
static JSValue elements[NODES];
static struct timespec start;
static int interrupt(JSRuntime *rt,void *opaque){
    (void)rt;(void)opaque;struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC,&now))return 1;
#ifdef LILT_BUNDLE_FRAME
    const int deadline_ms=1250; /* Still subject to 2s CPU / 3s wall for the whole worker. */
#else
    const int deadline_ms=180;
#endif
    return (now.tv_sec-start.tv_sec)*1000+(now.tv_nsec-start.tv_nsec)/1000000>deadline_ms;
}
static int has_class(const char *s,const char *name){
    size_t n=strlen(name);if(!n)return 0;
    while(*s){
        s+=strspn(s," \t\r\n\f");size_t k=strcspn(s," \t\r\n\f");
        if(n==k&&!memcmp(name,s,n))return 1;
        s+=k;
    }
    return 0;
}
static int node_id(JSValueConst obj){
    if(!JS_IsObject(obj))return -1;
    for(unsigned i=0;i<page.count;i++)
        if(vm_same_object(obj,elements[i]))return (int)i;
    return -1;
}
#include "shadow.h"
static int connected(unsigned idx){
    for(unsigned hops=0;hops<=page.count;hops++){
        if(idx==ORIGINAL_ROOT)return 1;
        if(idx>=page.count)return 0;
        idx=shadow_parent(idx);
    }
    return 0;
}
static int descendant(unsigned idx,unsigned root){
    for(unsigned hops=0;idx<page.count&&hops<page.count;hops++){
        idx=page.nodes[idx].parent;if(idx==root)return 1;
    }
    return 0;
}
static void setstr(JSContext *c,JSValue obj,const char *key,const char *text);
static int property(JSContext *c,JSValue v,const char *key,char *out,size_t cap);
static void setstr(JSContext *c,JSValue obj,const char *key,const char *text){
    JS_SetPropertyStr(c,obj,key,JS_NewString(c,text));
}
static int property(JSContext *c,JSValue v,const char *key,char *out,size_t cap){
    JSValue x=JS_GetPropertyStr(c,v,key);
    if(JS_IsException(x))return -1;
    if(JS_IsUndefined(x)||JS_IsNull(x)){JS_FreeValue(c,x);return 0;}
    size_t n=0;const char *s=JS_ToCStringLen(c,&n,x);
    if(!s){JS_FreeValue(c,x);return -1;}
    int ok=n<cap && !memchr(s,0,n);
    if(ok){memcpy(out,s,n);out[n]=0;}
    JS_FreeCString(c,s);JS_FreeValue(c,x);return ok?1:-1;
}
#ifdef LILT_TYPED_FIXTURE
#include "typed_html.h"
#endif
/* A bounded browser-owned DOM for the isolated single-frame runtime. */
static uint32_t serial;
static unsigned parser_script_count;
static uint8_t script_force_async[NODES];
#if LILT_FILE_CLASSIC
static uint8_t file_created[NODES],file_started[NODES];
static unsigned file_count,file_depth,file_bytes,file_created_count;
static int local_inserted(JSContext *c,int parent,const int *added,int n);
#else
static inline int local_inserted(JSContext *c,int parent,const int *added,int n){
    (void)c;(void)parent;(void)added;(void)n;return 0;
}
#endif
static int script_index(JSContext *);
static JSValue create_element(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode);
static void method(JSContext *c,JSValue o,const char *key,JSCFunctionMagic *fn,int nargs,int mode){
    JS_SetPropertyStr(c,o,key,JS_NewCFunctionMagic(c,fn,key,nargs,JS_CFUNC_generic_magic,mode));
}
#include "dom_console.h"
#include "dom_events.h"
#include "dom_input.h"
#ifdef LILT_TEST_NETWORK
static void dynamic_prepare(unsigned id);
static void dynamic_attach(unsigned id);
static void dynamic_copy(unsigned target,unsigned from);
static void dynamic_inert(unsigned id);
#endif
#include "dom_mutation.h"
#include "custom.h"
#include "dom_attrs.h"
#include "dom_selector.h"
#include "dom_tree.h"
#include "dom_custom.h"
#include "dom_shadow.h"
#include "dom_view.h"
static JSValue child_access(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    int id=node_id(self);
    if(id<0&&identical(self,ev_doc)){
        if(mode==1)return JS_TRUE;
        if(mode>=3&&mode<=5){
            int root=child_after(ORIGINAL_ROOT,0,page.count,1);
            if(mode==3)return mo_nodes(c,&root,root>=0);
            return mo_node(c,root);
        }
        return JS_NULL;
    }
    if(id<0)return JS_ThrowTypeError(c,"Expected node");
    JNode *n=&page.nodes[id];
    if(mode==0||mode==8){
        if(n->parent==ORIGINAL_ROOT&&mode==0)return JS_DupValue(c,ev_doc);
        if(n->parent>=page.count||(mode==8&&node_kind(page.nodes[n->parent].name)!=1))return JS_NULL;
        return JS_DupValue(c,elements[n->parent]);
    }
    if(mode==9){
        if(node_kind(n->name)==9)return JS_NULL;
        int doc=owner_of(id);return JS_DupValue(c,doc<0?ev_doc:elements[doc]);
    }
    if(mode==1){
        int p=id;while(shadow_parent(p)<page.count)p=(int)shadow_parent(p);
        return JS_NewBool(c,page.nodes[p].parent==ORIGINAL_ROOT||node_kind(page.nodes[p].name)==9);
    }
    if(mode==6||mode==7){
        int sibling=id;
        for(unsigned hops=0;hops<page.count;hops++){
            sibling=near_node(sibling,mode==7);
            if(sibling<0)return JS_NULL;
            if(*page.nodes[sibling].name!='#')return JS_DupValue(c,elements[sibling]);
        }
        return JS_NULL;
    }
    Selector *tree=calloc(1,sizeof *tree);
    if(!tree||!sel_tree(tree,id)){free(tree);return JS_ThrowRangeError(c,"Child traversal budget exceeded");}
    JSValue found=JS_NULL;
    if(mode==3){
        found=JS_NewArray(c);unsigned k=0;
        for(int j=tree->first[id];j>=0;j=tree->next[j])
            if(JS_SetPropertyUint32(c,found,k++,JS_DupValue(c,elements[j]))<0){JS_FreeValue(c,found);found=JS_EXCEPTION;break;}
    }else{
        int index=mode==5?tree->last[id]:tree->first[id];
        if(index>=0)found=JS_DupValue(c,elements[index]);
    }
    free(tree);return found;
}
#include "dom_rect.h"
#include "cssom.h"
#include "dom_tokens.h"
static void mse_element(JSContext *c,JSValue obj);
#ifdef LILT_LOCAL_WEBGPU
static int lg_web_canvas(JSContext *c,JSValue o,unsigned i);
#endif
static int node_prototypes(JSContext *c){
    if(edit_prototypes(c))return -1;
    static const char *props[]={"parentNode","isConnected",NULL,"children","firstElementChild","lastElementChild",
                                "previousElementSibling","nextElementSibling","parentElement","ownerDocument"};
    for(int k=0;k<10;k++){
        if(k==2)continue;
        if(k>=3&&k<=5){
            if(shadow_property(c,doc_proto,props[k],child_access,k,-1)||
               shadow_property(c,fragment_proto,props[k],child_access,k,-1)||
               shadow_property(c,ce_element,props[k],child_access,k,-1))return -1;
        }else if(k==6||k==7){
            if(shadow_property(c,ce_element,props[k],child_access,k,-1)||
               shadow_property(c,ce_data,props[k],child_access,k,-1))return -1;
        }else if(shadow_property(c,ce_node,props[k],child_access,k,-1))return -1;
    }
    method(c,ce_html,"click",dispatch_js,0,1);
    method(c,ce_element,"getBoundingClientRect",bounding_rect,0,0);
    method(c,ce_element,"getClientRects",bounding_rect,0,1);
    return 0;
}
static int init_node(JSContext *c,unsigned i){
    JNode *n=&page.nodes[i];int kind=node_kind(n->name);
    int video=!strcmp(n->name,"video"),audio=!strcmp(n->name,"audio");
    JSValue o=elements[i]=JS_NewObjectProto(c,kind==9?doc_proto:kind==11?fragment_proto:
                                           video?video_proto:audio?audio_proto:ce_proto_for(n->name));
    if(JS_IsException(o))return -1;
    if(video)mse_element(c,o);
#ifdef LILT_LOCAL_WEBGPU
    if(!strcmp(n->name,"canvas")&&lg_web_canvas(c,o,i))return -1;
#endif
    if(!strcmp(n->name,"script")&&script_index(c))return -1;
    if(n->field){
        setstr(c,o,"value",n->initial);
        if(n->field==SCRIPT_CHECK)JS_SetPropertyStr(c,o,"checked",JS_NewBool(c,n->checked));
    }
    char upper[64]={0};for(size_t j=0;j<sizeof upper;j++)upper[j]=n->name[j]>='a'&&n->name[j]<='z'?n->name[j]-32:n->name[j];
    if(kind==1){
        setstr(c,o,"tagName",upper);
        JS_DefinePropertyValueStr(c,o,"localName",JS_NewString(c,n->name),JS_PROP_ENUMERABLE);
        JS_DefinePropertyValueStr(c,o,"prefix",JS_NULL,JS_PROP_ENUMERABLE);
        JS_DefinePropertyValueStr(c,o,"namespaceURI",JS_NewString(c,"http://www.w3.org/1999/xhtml"),JS_PROP_ENUMERABLE);
    }
    setstr(c,o,"nodeName",kind==1?upper:n->name);
    JS_SetPropertyStr(c,o,"nodeType",JS_NewInt32(c,kind));
    JSValue style=JS_NewObjectProto(c,style_proto);
    if(JS_IsException(style)||attr_init(c,i,o,style)){JS_FreeValue(c,style);return -1;}
    JS_FreeValue(c,style); /* attr_styles owns the [SameObject] reference. */
    token_lists[i]=JS_NewObjectProto(c,token_proto);
    JS_DefinePropertyValueStr(c,o,"classList",JS_DupValue(c,token_lists[i]),JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
    if(kind==9)document_hooks(c,o,0);
    return 0;
}
static JSValue create_element(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;
    if(!argc)return JS_ThrowTypeError(c,"Expected a node description");
    if(page.count>=WIRE_NODES+parser_script_count)return JS_ThrowRangeError(c,"DOM capacity reached");
    size_t len=0;const char *s=JS_ToCStringLen(c,&len,argv[0]);
    if(!s)return JS_EXCEPTION;
    if(len>=(mode?TEXT:64)||memchr(s,0,len)||(!mode&&(!len||s[0]=='#'))){
        JS_FreeCString(c,s);return JS_ThrowRangeError(c,"Invalid element");
    }
#ifdef LILT_ISOLATED_ENTRY
    /* No dynamic script, child browsing context or script URL authority. */
    if(!mode&&(!strcasecmp(s,"script")||!strcasecmp(s,"iframe")||!strcasecmp(s,"object")||!strcasecmp(s,"embed"))){
        JS_FreeCString(c,s);return JS_ThrowTypeError(c,"Dynamic resource disabled");
    }
#endif
    unsigned i=page.count++;JNode *n=&page.nodes[i];memset(n,0,sizeof *n);
    n->index=ORIGINAL_ROOT;n->parent=DETACHED;n->order=++serial;
    if(mode){memcpy(n->name,"#text",6);memcpy(n->text,s,len);}
    else for(size_t k=0;k<len;k++)n->name[k]=s[k]>='A'&&s[k]<='Z'?s[k]+32:s[k];
    JS_FreeCString(c,s);
    owner[i]=node_id(self);
    if(!strcmp(n->name,"script")){
        script_force_async[i]=1;
#if LILT_FILE_CLASSIC
        if(page.local_inline){file_created[i]=1;file_created_count++;}
#endif
    }
    if(init_node(c,i)<0)return JS_EXCEPTION;
    int node=mode?(int)i:ce_create(c,(int)i);
    return node<0?JS_EXCEPTION:JS_DupValue(c,elements[node]);
}
/* Tab selection and iconification drive the worker's page lifecycle. Reading
 * state is side-effect free: never call a page getter just to discover whether
 * a dormant session needs a visibilitychange notification. */
static JSValue visibility_read(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int hidden){
    (void)argc;(void)argv;
    if(!identical(self,ev_doc))return JS_ThrowTypeError(c,"Not a Document");
    return hidden?JS_NewBool(c,page.hidden):JS_NewString(c,page.hidden?"hidden":"visible");
}
static int visibility_begin(JSContext *c,JSValue doc){
    const char *names[]={"visibilityState","hidden"};
    for(int i=0;i<2;i++){
        JSAtom key=JS_NewAtom(c,names[i]);
        JSValue get=JS_NewCFunctionMagic(c,visibility_read,names[i],0,JS_CFUNC_generic_magic,i);
        int ok=JS_DefinePropertyGetSet(c,doc,key,get,JS_UNDEFINED,JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,key);if(ok<1)return -1;
    }
    return 0;
}
static int visibility_listeners(JSContext *c){
    for(int i=0;i<observer_count;i++){
        Observer *l=&observers[i];
        if(!l->removed&&!strcmp(l->name,"visibilitychange")&&
           (identical(l->target,ev_doc)||identical(l->target,ev_global)))return 1;
    }
    JSAtom attr=JS_NewAtom(c,"onvisibilitychange");
    int found=JS_HasProperty(c,ev_doc,attr);
    if(!found)found=JS_HasProperty(c,ev_global,attr);
    JS_FreeAtom(c,attr);return found;
}
/* A plain button outside a form has no submission to initiate. It may
 * forward clicks just like an explicit type=button, never native URL/form
 * changes. Preserve explicit submit/reset and form association restrictions.
 * Check both logical and composed ancestors before granting that role. */
static int default_click_only(unsigned index){
    if(attr_value(index,"form"))return 0;
    for(unsigned composed=0;composed<2;composed++){
        unsigned i=index;
        for(unsigned n=0;n<page.count&&i<page.count;n++){
            if(!strcmp(page.nodes[i].name,"form"))return 0;
            i=composed?shadow_paint_parent(i):page.nodes[i].parent;
        }
        if(i<page.count)return 0;
    }
    return 1;
}
static int layout_watch(JSContext *c);
static int collect(JSContext *c,JSValue doc){
    int visible=visibility_listeners(c);if(visible<0)return -1;
    page.visibility_listener=(uint32_t)visible;
    int resizing=viewport_listening(c);if(resizing<0)return -1;
    page.resize_listener=(uint32_t)resizing;
    int watching=layout_watch(c);if(watching<0)return -1;
    page.layout_watch=(uint32_t)watching;
    if(property(c,doc,"title",page.title,TITLE)<0)return -1;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];JSValue o=elements[i];
        if(attr_flush(i))return -1;
        /* The host receives click controls only, never a form action. */
        if(n->index==ORIGINAL_ROOT&&!strcmp(n->name,"button")){
            const char *type=attr_value(i,"type");
            int click=(type&&!strcasecmp(type,"button"))||(!type&&default_click_only(i));
            n->field=click?SCRIPT_CLICK:0;
        }
        if(!strcmp(n->name,"video"))n->virtual_frame=video_source(i);
        if(!strcmp(n->name,"style")&&property(c,o,"media",n->media,sizeof n->media)<0)return -1;
        if(property(c,o,"id",n->id,sizeof n->id)<0)return -1;
        /* textContent represents the full subtree. Only our direct text belongs in the frame. */
        /* innerText currently follows textContent without style-dependent whitespace. */
        if(property(c,o,"className",n->classes,sizeof n->classes)<0)return -1;
        /* CSSOM serializes only on CSSOM writes. Unchanged source and raw
         * setAttribute values must not become canonicalized host edits. */
        const char *raw=attr_value(i,"style");
        if(raw&&strlen(raw)>=INLINE_CSS)return -1;
        strcpy(n->style,raw?raw:"");
    }
    return 0;
}
/* Drain microtasks after each lifecycle call, input dispatch or timer. */
static int jobs(JSContext *c,JSRuntime *rt){
    for(int steps=0;JS_IsJobPending(rt);steps++){
        JSContext *pending=NULL;
        if(steps>1000||interrupt(rt,NULL))return 1;
        if(JS_ExecutePendingJob(rt,&pending)<0&&
           (pending!=c||report_pending(c,page.address)<0))return 1;
    }
    return 0;
}
static int emit_event(JSContext *c,JSRuntime *rt,JSValue global,JSValue doc,int type){
    JSValue ev=new_event(c,type==1?"DOMContentLoaded":"load",0,type==1,0,0);
    if(JS_IsException(ev))return -1;
    JSValue value=dispatch(c,type==1?doc:global,ev);
    int failed=JS_IsException(value)||jobs(c,rt);
    JS_FreeValue(c,value);JS_FreeValue(c,ev);
    if(!failed&&type==2&&*page.onload){
        JSValue handler=JS_Eval(c,page.onload,strlen(page.onload),"body-onload.js",JS_EVAL_TYPE_GLOBAL);
        failed=JS_IsException(handler)||jobs(c,rt);JS_FreeValue(c,handler);
    }
    return failed;
}
#include "url_params.h"
#include "encoding.h"
#include "web_headers.h"
#include "web_payload.h"
#include "web_stream.h"
#include "web_tee.h"
#include "web_response.h"
#include "web_abort.h"
#include "web_request.h"
#include "web_xhr.h"
#include "script_element.h"
/* Read against the same public document address as script.src. This is
 * string reflection only: the host's navigation targets stay host-owned. */
static JSValue anchor_href(JSContext *c,const char *v){
    g_autofree char *resolved=resolve_url(page.address,v);
    return JS_NewString(c,resolved?resolved:v);
}
#ifdef LILT_TEST_NETWORK
#include "fetch_task.h"
#endif
#include "dom_mse.h"
#include "dom_timer.h"
#include "dom_observe.h"
#include "dom_session.h"
#include "web_module.h"
#ifdef LILT_LOCAL_WEBGPU
#if defined(LILT_TEST_NETWORK) || defined(LILT_ENTRY_FRAME) || defined(LILT_BUNDLE_FRAME)
#error Local GPU binding must never be linked with a network or observer realm
#endif
#include "../gpu/web_api.h"
#endif
static int execute(JSContext *c,JSRuntime *rt,int interactive){
    JSValue global=JS_GetGlobalObject(c),doc=JS_NewObject(c);
    if(JS_IsException(doc))return -1;
    JS_SetPropertyStr(c,global,"document",JS_DupValue(c,doc));
    JS_SetPropertyStr(c,global,"window",JS_DupValue(c,global));
    JS_SetPropertyStr(c,global,"self",JS_DupValue(c,global));
    JS_DefinePropertyValueStr(c,global,"top",JS_DupValue(c,global),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,global,"parent",JS_DupValue(c,global),JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
    JS_DefinePropertyValueStr(c,global,"frames",JS_DupValue(c,global),JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
    JS_DefinePropertyValueStr(c,global,"origin",JS_NewString(c,page.origin),JS_PROP_ENUMERABLE);
    JSValue navigator=JS_NewObject(c);
    JS_DefinePropertyValueStr(c,navigator,"userAgent",JS_NewString(c,page.agent),JS_PROP_ENUMERABLE);
    JS_SetPropertyStr(c,global,"navigator",JS_DupValue(c,navigator));
    setstr(c,doc,"title",page.title);setstr(c,doc,"readyState","loading");
    unsigned original=page.count;
    int status=console_start(c,global)||params_begin(c,global)||urls_begin(c,global)||codecs_begin(c,global)||headers_begin(c,global)||blob_begin(c,global)||byte_streams_begin(c,global)||tees_begin(c)||responses_begin(c,global)||style_prototype(c,global)||events_start(c,global,doc)||mo_begin(c,global)||ce_begin(c,global)||shadow_property(c,ce_element,"style",decl_reflect,0,1)||visibility_begin(c,doc)||viewport_begin(c,global)||rect_begin(c,global)||metric_begin(c,global)||layout_begin(c,global)||aborts_begin(c,global)||requests_begin(c,global,doc)||xhr_begin(c,global)||tokens_start(c,global)||tree_start(c,global,doc)||shadow_begin(c,global)||timers_begin(c,global)||input_init(c,global,navigator)||permissions_init(c,global,doc,navigator)||mse_begin(c,global);
#ifdef LILT_LOCAL_WEBGPU
    if(!status)status=lg_web_begin(c,global,navigator);
#endif
    if(!status&&JS_SetPrototype(c,navigator,ce_navigator)<0)status=1;
    JS_FreeValue(c,navigator);
#ifdef LILT_TEST_NETWORK
    dynamic_bytes=page.offsets[page.scripts];
    if(!status)method(c,global,"fetch",fetch_get,1,0);
#endif
#ifdef LILT_TYPED_FIXTURE
    if(!status)status=tt_begin(c,global);
#endif
    if(!status)status=script_dom_begin(c,global,doc);
    serial=page.count;
    for(unsigned i=0;i<original&&!status;i++){
        if(serial<page.nodes[i].order)serial=page.nodes[i].order;
        if(init_node(c,i)<0)status=1;
    }
    if(!status)status=script_parser_nodes(c,original);
    unsigned parsed=original+parser_script_count;
    if(!status&&(template_parse_hosts(c,parsed)<0||shadow_parse(c,parsed)<0))status=1;
    for(unsigned i=0;i<original&&!status;i++){
        JNode *n=&page.nodes[i];JSValue o=elements[i];
        if(*n->id&&shadow_tree_root((int)i)==-1){
            JSAtom id=JS_NewAtom(c,n->id);
            if(JS_HasProperty(c,global,id)==0)
                JS_DefinePropertyValue(c,global,id,JS_DupValue(c,o),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
            JS_FreeAtom(c,id);
        }
    }
#if LILT_FILE_CLASSIC
    style_committed=style_generation;
#endif
    if(!status)status=run_programs(c,rt,global,doc);
#ifdef LILT_TEST_NETWORK
    if(!status)status=fetch_drain(c,rt,0);
#endif
    if(!status)status=collect(c,doc);
    if(interactive&&!status)status=run_local_events(c,rt,doc,original);
    if(!interactive&&!status)mse_prepare(&page);
#ifdef LILT_TEST_NETWORK
    fetch_end(c);
#endif
#ifdef LILT_LOCAL_WEBGPU
    lg_web_end(c);
#endif
#ifdef LILT_TYPED_FIXTURE
    tt_end(c);
#endif
    JS_FreeValue(c,script_list);
    layout_end(c);rect_end(c);viewport_end(c);xhr_end(c);mse_stop(c);shadow_end(c);ce_end(c);mo_end(c);byte_streams_end(c);blob_end(c);codecs_end(c);urls_end(c);params_end(c);permissions_end(c);input_end(c);timers_end(c);tree_finish(c);events_finish(c);
    for(unsigned i=0;i<page.count;i++){JS_FreeValue(c,token_lists[i]);JS_FreeValue(c,elements[i]);}
    attr_finish(c); /* Release detached styles before the wire count shrinks. */
    if(!interactive&&!status)compact_output(original);
    JS_FreeValue(c,token_proto);
    style_end(c);JS_FreeValue(c,doc);JS_FreeValue(c,global);return status;
}
int main(int argc,char **argv){
    int interactive=argc==2&&!strcmp(argv[1],"--local-events");
    if(argc!=1&&!interactive)return 2;
#ifdef LILT_V8
    if(v8_before_input())return 9;
#else
    const struct rlimit cpu={1,1},mem={96u*1024*1024,96u*1024*1024},core={0,0};
    if(setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem)||setrlimit(RLIMIT_CORE,&core))return 9;
#endif
#ifdef LILT_TEST_NETWORK
    alarm(12);
#else
    alarm(interactive?900:2);
#endif
    if(protect())return 9;
    ScriptReady hello=ready_for(interactive);
    if(transfer(&hello,sizeof hello,1))return 9;
    if(transfer(&page,SCRIPT_HEADER,0)||!wire_identify(&page,FRAME_DOCUMENT,page.document_id,0)||
       page.timer_ms||transfer(page.nodes,page.count*sizeof(JNode),0))return 2;
    if(page.scripts){
        size_t length=page.offsets[page.scripts];
        source_bytes=malloc(length);
        program_info=calloc(page.scripts,sizeof *program_info);
        if(!source_bytes||!program_info)return 3;
        if(transfer(source_bytes,length,0)||transfer(program_info,page.scripts*sizeof *program_info,0))return 2;
        for(unsigned i=0;i<page.scripts;i++){
            size_t start_at=page.offsets[i],end=page.offsets[i+1];
#ifdef LILT_TEST_NETWORK
            if(page.descriptor[i]!=(program_info[i].kind==SCRIPT_DESCRIPTOR))return 2;
            if(page.descriptor[i]){
                if(!program_valid(program_info+i,page.count,i?program_info[i-1].order:0))return 2;
                continue;
            }
#endif
            if(source_bytes[end-1]||memchr(source_bytes+start_at,0,end-start_at-1)||
               !program_valid(program_info+i,page.count,i?program_info[i-1].order:0))return 2;
        }
    }
    if(!page.document_id||!memchr(page.origin,0,sizeof page.origin)||!memchr(page.address,0,sizeof page.address))return 2;
    if(page.local_inline&&(!LILT_FILE_CLASSIC||page.local_inline!=1||page.local_inputs!=1||
                           strcmp(page.address,"file:///index.html")))return 2;
    if(page.local_inputs>1||page.capture_allowed>DEVICE_ALL||(page.capture_all&~page.capture_allowed)||
       page.local_inputs!=(!strcmp(page.address,"file:///index.html"))||
       page.log.count||page.faults||page.hidden>1||page.visibility_listener||page.resize_listener||page.layout_watch||!viewport_valid(page.viewport)||
       page.progressive>1||(page.progressive&&(!interactive||!page.mse_allowed))||page.prefix_offset||page.prefix_bytes||page.audio_offset||page.audio_bytes||
       page.mse_allowed>1||page.clip.bytes||page.clip.count||page.audio.bytes||page.audio.count||page.media_action||page.media_seek_us)return 2;
#ifdef LILT_LOCAL_WEBGPU
    static const LgWebFrame blank;
    if(interactive||!page.local_inputs||!page.web_generation||page.web_mode>LG_SOFTWARE||
       memcmp(&page.web_output,&blank,sizeof blank))return 2;
#endif
    if(page.title[TITLE-1]||page.agent[512]||page.onload[1023])return 2;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];
        for(unsigned k=0;k<EXTRA_ATTRS;k++)if(n->attrs[k].name[47]||n->attrs[k].value[191])return 2;
        if(!layout_valid(n->box)||n->virtual_frame||n->field>SCRIPT_CHECK||n->checked>1||n->initial[sizeof n->initial-1])return 2;
        if(n->present>15||n->name[63]||n->id[127]||n->media[127]||n->classes[255]||n->style[INLINE_CSS-1]||n->text[TEXT-1])return 2;
    }
    JSRuntime *rt=JS_NewRuntime();if(!rt)return 3;
#ifndef LILT_V8
    JS_SetCanBlock(rt,0);
    JS_SetMemoryLimit(rt,16u*1024*1024);JS_SetMaxStackSize(rt,384u*1024);
#endif
    JSContext *c=JS_NewContext(rt);if(!c)return 3;
    if(clock_gettime(CLOCK_MONOTONIC,&start))return 9;
    JS_SetInterruptHandler(rt,interrupt,NULL);
    int status=execute(c,rt,interactive);
    JS_FreeContext(c);JS_FreeRuntime(rt);
    int rc=status?4:0;
    if(!status&&!interactive&&(!wire_seal(&page,FRAME_INITIAL,0)||
       transfer(&page,page.frame_bytes,1)||mse_send(&page)))rc=5;
    free(source_bytes);free(program_info);
    for(int i=0;i<2;i++)g_clear_pointer(&mse.tracks[i].sealed,g_bytes_unref);
    return rc;
}
