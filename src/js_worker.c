/* Separate QuickJS process. Never links the QuickJS OS or std modules.
 * The parent only submits explicitly enabled local-script pages. */
#define _GNU_SOURCE
#include "script_wire.h"
#include "quickjs.h"
#include <errno.h>
#include <ctype.h>
#include <math.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

static ScriptPage page;
/* These buffers live in the worker realm only. Their checked lengths are
 * covered by the address-space ceiling even though the VM heap is separate. */
static char *source_bytes;
static ProgramInfo *program_info;
static JSValue elements[NODES];
static struct timespec start;
static int interrupt(JSRuntime *rt,void *opaque){
    (void)rt;(void)opaque;struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC,&now))return 1;
    return (now.tv_sec-start.tv_sec)*1000+(now.tv_nsec-start.tv_nsec)/1000000>180;
}
static int protect(void){
#if defined(__x86_64__)
#define LILT_ARCH AUDIT_ARCH_X86_64
#elif defined(__aarch64__)
#define LILT_ARCH AUDIT_ARCH_AARCH64
#else
    return -1;
#endif
#ifdef LILT_ARCH
#define ALLOW(sys) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_##sys,0,1),BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
    struct sock_filter rules[]={
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,arch)),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,LILT_ARCH,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,nr)),
        /* Establish confinement before input. The only I/O channels are
         * the private stdin/stdout pipes opened by our parent process. */
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_read,0,4),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[0])),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,STDIN_FILENO,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_write,0,4),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[0])),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,STDOUT_FILENO,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        /* QuickJS interprets bytecode. New mappings must be anonymous and
         * never executable. No file-backed mappings or mprotect authority. */
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_mmap,0,6),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[2])),
        BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,PROT_EXEC,3,0),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[3])),
        BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,MAP_ANONYMOUS,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        ALLOW(exit),ALLOW(exit_group),ALLOW(brk),ALLOW(munmap),
        ALLOW(mremap),ALLOW(madvise),ALLOW(futex),ALLOW(clock_gettime),ALLOW(gettimeofday),
        ALLOW(rt_sigreturn),ALLOW(rt_sigprocmask),ALLOW(getrandom),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM)
    };
    struct sock_fprog p={.len=sizeof rules/sizeof *rules,.filter=rules};
    return prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)||prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&p);
#endif
}
static int transfer(void *buf,size_t left,int output){
    char *p=buf;
    while(left){
        ssize_t n=output?write(STDOUT_FILENO,p,left):read(STDIN_FILENO,p,left);
        if(n<=0)return -1;
        p+=n;left-=(size_t)n;
    }
    return 0;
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
        if(JS_IsObject(elements[i])&&JS_VALUE_GET_PTR(obj)==JS_VALUE_GET_PTR(elements[i]))return (int)i;
    return -1;
}
static int connected(unsigned idx){
    for(unsigned hops=0;hops<=page.count;hops++){
        if(idx==ORIGINAL_ROOT)return 1;
        if(idx>=page.count)return 0;
        idx=page.nodes[idx].parent;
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
/* A bounded browser-owned DOM for the isolated single-frame runtime. */
static uint32_t serial;
static JSValue create_element(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode);
static void method(JSContext *c,JSValue o,const char *key,JSCFunctionMagic *fn,int nargs,int mode){
    JS_SetPropertyStr(c,o,key,JS_NewCFunctionMagic(c,fn,key,nargs,JS_CFUNC_generic_magic,mode));
}
#include "dom_console.h"
#include "dom_events.h"
#include "dom_input.h"
#include "dom_attrs.h"
#include "dom_selector.h"
#include "dom_tree.h"
static JSValue child_access(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    int id=node_id(self);if(id<0)return JS_NULL;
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
        int p=id;while(page.nodes[p].parent<page.count)p=(int)page.nodes[p].parent;
        return JS_NewBool(c,page.nodes[p].parent==ORIGINAL_ROOT||node_kind(page.nodes[p].name)==9);
    }
    if(mode==2){
        JSValue text=JS_GetPropertyStr(c,self,"textContent");
        const char *s=JS_ToCString(c,text);int nonempty=s&&*s;JS_FreeCString(c,s);JS_FreeValue(c,text);
        if(nonempty)return JS_GetPropertyStr(c,self,"__text");
    }
    Selector *tree=calloc(1,sizeof *tree);
    if(!tree||!sel_tree(tree,id)){free(tree);return JS_ThrowRangeError(c,"Child traversal budget exceeded");}
    JSValue found=JS_NULL;
    if(mode==3){
        found=JS_NewArray(c);unsigned k=0;
        for(int j=tree->first[id];j>=0;j=tree->next[j])
            if(JS_SetPropertyUint32(c,found,k++,JS_DupValue(c,elements[j]))<0){JS_FreeValue(c,found);found=JS_EXCEPTION;break;}
    }else{
        int index=mode==5?tree->last[id]:mode==6?tree->prev[id]:mode==7?tree->next[id]:tree->first[id];
        if(mode==2)for(unsigned j=0;j<page.count;j++)if(page.nodes[j].parent==(unsigned)id&&
            (index<0||page.nodes[j].order<page.nodes[index].order))index=(int)j;
        if(index>=0)found=JS_DupValue(c,elements[index]);
    }
    free(tree);return found;
}
static JSValue proxy_text(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode,JSValue *bound){
    (void)self;
    if(!mode)return JS_GetPropertyStr(c,bound[0],"textContent");
    if(argc>0&&JS_SetPropertyStr(c,bound[0],"textContent",JS_DupValue(c,argv[0]))<0)return JS_EXCEPTION;
    return JS_UNDEFINED;
}
static JSValue append_or_remove(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    int id=node_id(self);
    if(id<0)return JS_ThrowTypeError(c,"Not an element");
    if(mode==2){owner[id]=owner_of(id);page.nodes[id].parent=DETACHED;return JS_UNDEFINED;}
    if(mode!=3&&!argc)return JS_ThrowTypeError(c,"Missing child");
    for(int arg=0;arg<(mode==3?argc:1);arg++){
        int kid=node_id(argv[arg]);
        if(kid<0&&mode==3){
            JSValue leaf=create_element(c,JS_UNDEFINED,1,&argv[arg],1);
            if(JS_IsException(leaf))return JS_EXCEPTION;
            kid=node_id(leaf);JS_FreeValue(c,leaf);
        }
        if(kid<0||kid==id||descendant((unsigned)id,(unsigned)kid))
            return JS_ThrowTypeError(c,"Invalid child");
        JNode *node=&page.nodes[kid];
        if(mode==1){
            if(node->parent!=(unsigned)id)return JS_ThrowTypeError(c,"Not a child");
            owner[kid]=owner_of(kid);node->parent=DETACHED;
        }else if(attach_one(c,id,kid))return JS_EXCEPTION;
        if(mode!=3)return JS_DupValue(c,elements[kid]);
    }
    return JS_UNDEFINED;
}
static JSValue bounding_rect(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;(void)mode;
    int id=node_id(self);if(id<0)return JS_ThrowTypeError(c,"Not an element");
    JNode *n=&page.nodes[id];
    JSValue o=JS_NewObject(c);
    if(JS_IsException(o))return o;
    double x=n->x,y=n->y,w=n->w,h=n->h;
    if(!connected((unsigned)id))x=y=w=h=0;
    const char *keys[]={"x","y","width","height","left","top","right","bottom"};
    double vals[]={x,y,w,h,x,y,x+w,y+h};
    for(unsigned i=0;i<8;i++)JS_SetPropertyStr(c,o,keys[i],JS_NewFloat64(c,vals[i]));
    return o;
}
#include "cssom.h"
#include "dom_tokens.h"
static void mse_element(JSContext *c,JSValue obj);
#ifdef LILT_TEST_NETWORK
static void dynamic_element(JSContext *c,JSValue obj);
#endif
static int init_node(JSContext *c,unsigned i){
    JNode *n=&page.nodes[i];int kind=node_kind(n->name);
    int video=!strcmp(n->name,"video"),audio=!strcmp(n->name,"audio");
    JSValue o=elements[i]=JS_NewObjectProto(c,kind==9?doc_proto:kind==11?fragment_proto:
                                           video?video_proto:audio?audio_proto:proto_target);
    if(JS_IsException(o))return -1;
    if(video)mse_element(c,o);
#ifdef LILT_TEST_NETWORK
    if(!strcmp(n->name,"script"))dynamic_element(c,o);
#endif
    setstr(c,o,"textContent",n->text);
    if(n->field){
        setstr(c,o,"value",n->initial);
        if(n->field==SCRIPT_CHECK)JS_SetPropertyStr(c,o,"checked",JS_NewBool(c,n->checked));
    }
    char upper[64]={0};for(size_t j=0;j<sizeof upper;j++)upper[j]=n->name[j]>='a'&&n->name[j]<='z'?n->name[j]-32:n->name[j];
    if(kind==1)setstr(c,o,"tagName",upper);
    setstr(c,o,"nodeName",kind==1?upper:n->name);
    JS_SetPropertyStr(c,o,"nodeType",JS_NewInt32(c,kind));
    JSValue style=JS_NewObjectProto(c,style_proto);
    if(JS_IsException(style)||attr_init(c,i,o,style)){JS_FreeValue(c,style);return -1;}
    JS_SetPropertyStr(c,o,"style",style);
    token_lists[i]=JS_NewObjectProto(c,token_proto);
    JS_DefinePropertyValueStr(c,o,"classList",JS_DupValue(c,token_lists[i]),JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
    JSValue leaf=n->name[0]=='#'?JS_DupValue(c,o):JS_NewObject(c);
    JSAtom key=JS_NewAtom(c,"data");
    JS_DefinePropertyGetSet(c,leaf,key,JS_NewCFunctionData(c,proxy_text,0,0,1,&o),
       JS_NewCFunctionData(c,proxy_text,1,1,1,&o),JS_PROP_ENUMERABLE);JS_FreeAtom(c,key);
    JS_SetPropertyStr(c,o,"__text",leaf);
    static const char *props[]={"parentNode","isConnected","firstChild","children","firstElementChild","lastElementChild",
                                "previousElementSibling","nextElementSibling","parentElement","ownerDocument"};
    for(int k=0;k<(kind==9?9:10);k++){
        JSAtom attr=JS_NewAtom(c,props[k]);
        JS_DefinePropertyGetSet(c,o,attr,JS_NewCFunctionMagic(c,child_access,props[k],0,JS_CFUNC_generic_magic,k),JS_UNDEFINED,JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,attr);
    }
    if(kind==9)document_hooks(c,o,0);
    else{
        selectors(c,o,0);
        method(c,o,"cloneNode",clone_js,0,0);
    }
    method(c,o,"click",dispatch_js,0,1);
    method(c,o,"appendChild",append_or_remove,1,0);method(c,o,"removeChild",append_or_remove,1,1);
    method(c,o,"remove",append_or_remove,0,2);method(c,o,"append",append_or_remove,1,3);
    method(c,o,"getBoundingClientRect",bounding_rect,0,0);
    const char *metrics[]={"offsetLeft","offsetTop","offsetWidth","offsetHeight","clientWidth","clientHeight"};
    const double sizes[]={n->x,n->y,n->w,n->h,n->cw,n->ch};
    for(unsigned i=0;i<6;i++)JS_DefinePropertyValueStr(c,o,metrics[i],JS_NewFloat64(c,round(sizes[i])),JS_PROP_ENUMERABLE);
    return 0;
}
static JSValue create_element(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;
    if(!argc)return JS_ThrowTypeError(c,"Expected a node description");
    if(page.count>=NODES)return JS_ThrowRangeError(c,"DOM capacity reached");
    size_t len=0;const char *s=JS_ToCStringLen(c,&len,argv[0]);
    if(!s)return JS_EXCEPTION;
    if(len>=(mode?TEXT:64)||memchr(s,0,len)||(!mode&&(!len||s[0]=='#'))){
        JS_FreeCString(c,s);return JS_ThrowRangeError(c,"Invalid element");
    }
    unsigned i=page.count++;JNode *n=&page.nodes[i];memset(n,0,sizeof *n);
    n->index=ORIGINAL_ROOT;n->parent=DETACHED;n->order=++serial;
    if(mode){memcpy(n->name,"#text",6);memcpy(n->text,s,len);}
    else for(size_t k=0;k<len;k++)n->name[k]=s[k]>='A'&&s[k]<='Z'?s[k]+32:s[k];
    JS_FreeCString(c,s);
    owner[i]=node_id(self);
    if(init_node(c,i)<0)return JS_EXCEPTION;
    return JS_DupValue(c,elements[i]);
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
static int collect(JSContext *c,JSValue doc){
    int visible=visibility_listeners(c);if(visible<0)return -1;
    page.visibility_listener=(uint32_t)visible;
    if(property(c,doc,"title",page.title,TITLE)<0)return -1;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];JSValue o=elements[i];
        if(attr_flush(i))return -1;
        /* Only explicitly non-submitting buttons can become new interactive
         * controls. A different type never becomes a native form action. */
        if(n->index==ORIGINAL_ROOT&&!strcmp(n->name,"button")){
            const char *type=attr_value(i,"type");
            if(type&&!strcmp(type,"button"))n->field=SCRIPT_CLICK;
        }
        if(!strcmp(n->name,"video"))n->virtual_frame=video_source(i);
        if(!strcmp(n->name,"style")&&property(c,o,"media",n->media,sizeof n->media)<0)return -1;
        if(property(c,o,"id",n->id,sizeof n->id)<0)return -1;
        if(property(c,o,"textContent",n->text,TEXT)<0)return -1;
        if(property(c,o,"innerText",n->text,TEXT)<0)return -1;
        if(property(c,o,"className",n->classes,sizeof n->classes)<0)return -1;
        JSValue style=JS_GetPropertyStr(c,o,"style");
        if(JS_IsException(style))return -1;
        if(JS_IsObject(style)){
            if(property(c,style,"cssText",n->style,INLINE_CSS)<0){JS_FreeValue(c,style);return -1;}
        }
        JS_FreeValue(c,style);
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
#ifdef LILT_TEST_NETWORK
#include "fetch_task.h"
#endif
#include "dom_mse.h"
#include "dom_timer.h"
#include "dom_session.h"
#include "web_module.h"
static int execute(JSContext *c,JSRuntime *rt,int interactive){
    JSValue global=JS_GetGlobalObject(c),doc=JS_NewObject(c);
    if(JS_IsException(doc))return -1;
    JS_SetPropertyStr(c,global,"document",JS_DupValue(c,doc));
    JS_SetPropertyStr(c,global,"window",JS_DupValue(c,global));
    JS_SetPropertyStr(c,global,"self",JS_DupValue(c,global));
    JS_DefinePropertyValueStr(c,global,"origin",JS_NewString(c,page.origin),JS_PROP_ENUMERABLE);
    JSValue navigator=JS_NewObject(c);
    JS_DefinePropertyValueStr(c,navigator,"userAgent",JS_NewString(c,page.agent),JS_PROP_ENUMERABLE);
    JS_SetPropertyStr(c,global,"navigator",JS_DupValue(c,navigator));
    setstr(c,doc,"title",page.title);setstr(c,doc,"readyState","loading");
    unsigned original=page.count;
    int status=console_start(c,global)||params_begin(c,global)||urls_begin(c,global)||codecs_begin(c,global)||headers_begin(c,global)||blob_begin(c,global)||byte_streams_begin(c,global)||tees_begin(c)||responses_begin(c,global)||style_prototype(c)||events_start(c,global,doc)||visibility_begin(c,doc)||aborts_begin(c,global)||requests_begin(c,global,doc)||tokens_start(c,global)||tree_start(c,global,doc)||timers_begin(c,global)||input_init(c,global,navigator)||mse_begin(c,global);
    JS_FreeValue(c,navigator);
#ifdef LILT_TEST_NETWORK
    if(!status)status=dynamic_begin(c,doc);
    if(!status)method(c,global,"fetch",fetch_get,1,0);
#endif
    serial=page.count;
    for(unsigned i=0;i<page.count&&!status;i++){
        if(init_node(c,i)<0){status=1;break;}
        JNode *n=&page.nodes[i];JSValue o=elements[i];
        if(*n->id){
            JSAtom id=JS_NewAtom(c,n->id);
            if(JS_HasProperty(c,global,id)==0)
                JS_DefinePropertyValue(c,global,id,JS_DupValue(c,o),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
            JS_FreeAtom(c,id);
        }
    }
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
    mse_stop(c);byte_streams_end(c);blob_end(c);codecs_end(c);urls_end(c);params_end(c);input_end(c);timers_end(c);tree_finish(c);events_finish(c);
    for(unsigned i=0;i<page.count;i++){JS_FreeValue(c,token_lists[i]);JS_FreeValue(c,elements[i]);}
    if(!interactive&&!status)compact_output(original);
    JS_FreeValue(c,token_proto);
    JS_FreeValue(c,style_proto);JS_FreeValue(c,doc);JS_FreeValue(c,global);return status;
}
int main(int argc,char **argv){
    int interactive=argc==2&&!strcmp(argv[1],"--local-events");
    if(argc!=1&&!interactive)return 2;
    const struct rlimit cpu={1,1},mem={96u*1024*1024,96u*1024*1024},core={0,0};
    if(setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem)||setrlimit(RLIMIT_CORE,&core))return 9;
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
            if(source_bytes[end-1]||memchr(source_bytes+start_at,0,end-start_at-1)||
               program_info[i].kind>MODULE_PRELOAD||program_info[i].url[sizeof program_info[i].url-1]||
               (program_info[i].kind==MODULE_PRELOAD&&!*program_info[i].url))return 2;
        }
    }
    if(!page.document_id||!memchr(page.origin,0,sizeof page.origin)||!memchr(page.address,0,sizeof page.address))return 2;
    if(page.log.count||page.faults||page.hidden>1||page.visibility_listener||page.progressive>1||(page.progressive&&(!interactive||!page.mse_allowed))||page.prefix_offset||page.prefix_bytes||page.audio_offset||page.audio_bytes||
       page.mse_allowed>1||page.clip.bytes||page.clip.count||page.audio.bytes||page.audio.count||page.media_action||page.media_seek_us)return 2;
    if(page.title[TITLE-1]||page.agent[512]||page.onload[1023])return 2;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];
        for(unsigned k=0;k<EXTRA_ATTRS;k++)if(n->attrs[k].name[47]||n->attrs[k].value[191])return 2;
        if(n->virtual_frame||n->field>SCRIPT_CHECK||n->checked>1||n->initial[sizeof n->initial-1])return 2;
        if(n->present>15||n->name[63]||n->id[127]||n->media[127]||n->classes[255]||n->style[INLINE_CSS-1]||n->text[TEXT-1])return 2;
    }
    JSRuntime *rt=JS_NewRuntime();if(!rt)return 3;
    JS_SetCanBlock(rt,0);
    JS_SetMemoryLimit(rt,16u*1024*1024);JS_SetMaxStackSize(rt,384u*1024);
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
