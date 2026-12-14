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
#include <sys/prctl.h>
#include <sys/syscall.h>

static ScriptPage page;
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
        ALLOW(write),ALLOW(exit),ALLOW(exit_group),ALLOW(brk),ALLOW(mmap),ALLOW(munmap),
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
static JSValue find_node(JSContext *ctx,JSValueConst self,int argc,JSValueConst *argv,int mode){
    if(argc<1)return JS_ThrowTypeError(ctx,"Expected a selector");
    const char *s=JS_ToCString(ctx,argv[0]);if(!s)return JS_EXCEPTION;
    int all=mode>=2,root=node_id(self);JSValue result=all?JS_NewArray(ctx):JS_NULL;unsigned idx=0;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];
        if(n->name[0]=='#'||(root>=0?!descendant(i,(unsigned)root):!connected(i)))continue;
        char id[128]={0},cls[256]={0};
        if(property(ctx,elements[i],"id",id,sizeof id)<0||property(ctx,elements[i],"className",cls,sizeof cls)<0){
            JS_FreeValue(ctx,result);JS_FreeCString(ctx,s);return JS_EXCEPTION;
        }
        int yes=mode==0?*s&&!strcmp(s,id):mode==3?!strcasecmp(s,n->name)||!strcmp(s,"*"):mode==4?has_class(cls,s):
            (*s=='#'?s[1]&&!strcmp(s+1,id):*s=='.'?has_class(cls,s+1):!strcasecmp(s,n->name)||!strcmp(s,"*"));
        if(yes){
            if(all)JS_SetPropertyUint32(ctx,result,idx++,JS_DupValue(ctx,elements[i]));
            else{result=JS_DupValue(ctx,elements[i]);break;}
        }
    }
    JS_FreeCString(ctx,s);return result;
}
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
static void selectors(JSContext *c,JSValue o,int document){
    static const char *keys[]={"getElementById","querySelector","querySelectorAll","getElementsByTagName","getElementsByClassName"};
    for(int i=document?0:1;i<5;i++)method(c,o,keys[i],find_node,1,i);
}
static JSValue child_access(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    int id=node_id(self);if(id<0)return JS_NULL;
    JNode *n=&page.nodes[id];
    if(mode==0)return n->parent<page.count?JS_DupValue(c,elements[n->parent]):JS_NULL;
    if(mode==1)return JS_NewBool(c,connected((unsigned)id));
    if(mode==2){
        JSValue text=JS_GetPropertyStr(c,self,"textContent");
        const char *s=JS_ToCString(c,text);int nonempty=s&&*s;JS_FreeCString(c,s);JS_FreeValue(c,text);
        if(nonempty)return JS_GetPropertyStr(c,self,"__text");
    }
    JSValue found=mode==3?JS_NewArray(c):JS_NULL;unsigned idx=0,best=UINT32_MAX;
    for(unsigned i=0;i<page.count;i++){
        JNode *k=&page.nodes[i];
        if(k->parent!=(unsigned)id||(k->name[0]=='#'&&mode!=2))continue;
        if(mode==3)JS_SetPropertyUint32(c,found,idx++,JS_DupValue(c,elements[i]));
        else if(k->order<best){JS_FreeValue(c,found);found=JS_DupValue(c,elements[i]);best=k->order;}
    }
    return found;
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
    if(mode==2){page.nodes[id].parent=DETACHED;return JS_UNDEFINED;}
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
            node->parent=DETACHED;
        }else{
            if(serial>=100000)return JS_ThrowRangeError(c,"Too many mutations");
            node->parent=(unsigned)id;node->order=++serial;
        }
        if(mode!=3)return JS_DupValue(c,elements[kid]);
    }
    return JS_UNDEFINED;
}
static JSValue data_attr(JSContext *c,JSValueConst self,const char *key,JSValueConst *argv,int mode){
    int id=node_id(self);if(id<0)return JS_ThrowTypeError(c,"Not an element");
    JNode *n=&page.nodes[id];
    unsigned at=EXTRA_ATTRS,spare=EXTRA_ATTRS;
    for(unsigned i=0;i<EXTRA_ATTRS;i++){
        if(!strcasecmp(n->attrs[i].name,key)){at=i;break;}
        if(!*n->attrs[i].name&&spare==EXTRA_ATTRS)spare=i;
    }
    int present=at!=EXTRA_ATTRS&&n->attrs[at].present;
    if(mode==3)return JS_NewBool(c,present);
    if(mode==0)return present?JS_NewString(c,n->attrs[at].value):JS_NULL;
    if(mode==2){if(present)n->attrs[at].present=0;return JS_UNDEFINED;}
    if(at==EXTRA_ATTRS)at=spare;
    if(at==EXTRA_ATTRS||strlen(key)>=sizeof n->attrs[at].name)
        return JS_ThrowRangeError(c,"Too many attributes");
    size_t len=0;const char *value=JS_ToCStringLen(c,&len,argv[1]);
    if(!value)return JS_EXCEPTION;
    if(len>=sizeof n->attrs[at].value||memchr(value,0,len)){
        JS_FreeCString(c,value);return JS_ThrowRangeError(c,"Invalid attribute");
    }
    for(size_t k=0;k<=strlen(key);k++)n->attrs[at].name[k]=(char)tolower((unsigned char)key[k]);
    memcpy(n->attrs[at].value,value,len+1);n->attrs[at].present=1;JS_FreeCString(c,value);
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
static JSValue attr_op(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    if(argc<(mode==1?2:1))return JS_ThrowTypeError(c,"Missing attribute");
    const char *k=JS_ToCString(c,argv[0]);if(!k)return JS_EXCEPTION;
    if(!strncasecmp(k,"data-",5)||!strncasecmp(k,"aria-",5)||!strcasecmp(k,"title")||!strcasecmp(k,"role")){
        JSValue v=data_attr(c,self,k,argv,mode);JS_FreeCString(c,k);return v;
    }
    const char *key=!strcasecmp(k,"class")?"className":!strcasecmp(k,"id")?"id":!strcasecmp(k,"style")?"cssText":!strcasecmp(k,"media")?"media":NULL;
    JS_FreeCString(c,k);
    if(!key)return mode==0?JS_NULL:mode==3?JS_FALSE:JS_UNDEFINED;
    JSValue target=!strcmp(key,"cssText")?JS_GetPropertyStr(c,self,"style"):JS_DupValue(c,self);
    if(JS_IsException(target))return JS_EXCEPTION;
    JSValue result=JS_UNDEFINED;
    if(mode==0)result=JS_GetPropertyStr(c,target,key);
    else if(mode==3){
        JSValue v=JS_GetPropertyStr(c,target,key);
        result=JS_NewBool(c,JS_ToBool(c,v));JS_FreeValue(c,v);
    }else{
        JSValue v=mode==1?JS_ToString(c,argv[1]):JS_NewString(c,"");
        if(JS_IsException(v)||JS_SetPropertyStr(c,target,key,v)<0)result=JS_EXCEPTION;
    }
    JS_FreeValue(c,target);return result;
}
#include "cssom.h"
static JSValue token_op(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode,JSValue *bound){
    (void)self;
    char current[256]={0};
    if(property(c,bound[0],"className",current,sizeof current)<0)return JS_EXCEPTION;
    int found=0;
    for(int i=0;i<argc;i++){
        const char *token=JS_ToCString(c,argv[i]);
        if(!token)return JS_EXCEPTION;
        if(!*token||strpbrk(token," \t\n\f\r")){JS_FreeCString(c,token);return JS_ThrowTypeError(c,"Invalid class token");}
        found=has_class(current,token);
        if(mode==2){JS_FreeCString(c,token);return JS_NewBool(c,found);}
        int add=mode==0||(mode==3&&(argc>1?JS_ToBool(c,argv[1]):!found));
        if(add&&!found){
            size_t len=strlen(current),n=strlen(token);
            if(len+n+1>=sizeof current){JS_FreeCString(c,token);return JS_ThrowRangeError(c,"Too many classes");}
            if(len)current[len++]=' ';
            memcpy(current+len,token,n+1);
        }else if(!add&&found){
            char buf[256]={0},*save=NULL;
            for(char *it=strtok_r(current," \t\n\f\r",&save);it;it=strtok_r(NULL," \t\n\f\r",&save)){
                if(!strcmp(it,token))continue;
                if(*buf)strcat(buf," ");
                strcat(buf,it);
            }
            memcpy(current,buf,sizeof buf);
        }
        JS_FreeCString(c,token);found=add;if(mode==3)break;
    }
    setstr(c,bound[0],"className",current);
    return mode==3?JS_NewBool(c,found):JS_UNDEFINED;
}
static int init_node(JSContext *c,unsigned i){
    JNode *n=&page.nodes[i];JSValue o=elements[i]=JS_NewObject(c);
    if(JS_IsException(o))return -1;
    if(!strcmp(n->name,"style"))setstr(c,o,"media",n->media);
    setstr(c,o,"id",n->id);setstr(c,o,"className",n->classes);setstr(c,o,"textContent",n->text);
    char upper[64]={0};for(size_t j=0;j<sizeof upper;j++)upper[j]=n->name[j]>='a'&&n->name[j]<='z'?n->name[j]-32:n->name[j];
    setstr(c,o,"tagName",upper);setstr(c,o,"nodeName",n->name[0]=='#'?"#text":upper);
    JS_SetPropertyStr(c,o,"nodeType",JS_NewInt32(c,n->name[0]=='#'?3:1));
    JSValue style=JS_NewObjectProto(c,style_proto);setstr(c,style,"cssText",n->style);
    JS_SetPropertyStr(c,o,"style",style);
    JSValue list=JS_NewObject(c);
    static const char *tokens[]={"add","remove","contains","toggle"};
    for(int k=0;k<4;k++)JS_SetPropertyStr(c,list,tokens[k],JS_NewCFunctionData(c,token_op,1,k,1,&o));
    JS_SetPropertyStr(c,o,"classList",list);
    JSValue leaf=n->name[0]=='#'?JS_DupValue(c,o):JS_NewObject(c);
    JSAtom key=JS_NewAtom(c,"data");
    JS_DefinePropertyGetSet(c,leaf,key,JS_NewCFunctionData(c,proxy_text,0,0,1,&o),
       JS_NewCFunctionData(c,proxy_text,1,1,1,&o),JS_PROP_ENUMERABLE);JS_FreeAtom(c,key);
    JS_SetPropertyStr(c,o,"__text",leaf);
    static const char *props[]={"parentNode","isConnected","firstChild","children","firstElementChild"};
    for(int k=0;k<5;k++){
        JSAtom attr=JS_NewAtom(c,props[k]);
        JS_DefinePropertyGetSet(c,o,attr,JS_NewCFunctionMagic(c,child_access,props[k],0,JS_CFUNC_generic_magic,k),JS_UNDEFINED,JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,attr);
    }
    selectors(c,o,0);
    method(c,o,"appendChild",append_or_remove,1,0);method(c,o,"removeChild",append_or_remove,1,1);
    method(c,o,"remove",append_or_remove,0,2);method(c,o,"append",append_or_remove,1,3);
    method(c,o,"getBoundingClientRect",bounding_rect,0,0);
    const char *metrics[]={"offsetLeft","offsetTop","offsetWidth","offsetHeight","clientWidth","clientHeight"};
    const double sizes[]={n->x,n->y,n->w,n->h,n->cw,n->ch};
    for(unsigned i=0;i<6;i++)JS_DefinePropertyValueStr(c,o,metrics[i],JS_NewFloat64(c,round(sizes[i])),JS_PROP_ENUMERABLE);
    method(c,o,"hasAttribute",attr_op,1,3);
    method(c,o,"getAttribute",attr_op,1,0);method(c,o,"setAttribute",attr_op,2,1);method(c,o,"removeAttribute",attr_op,1,2);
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
    if(init_node(c,i)<0)return JS_EXCEPTION;
    return JS_DupValue(c,elements[i]);
}
static int collect(JSContext *c,JSValue doc){
    if(property(c,doc,"title",page.title,TITLE)<0)return -1;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];JSValue o=elements[i];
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
/* One deterministic load lifecycle. No background timers or external fetch. */
typedef struct {JSValue target,fn;int type;} Listener;
static Listener listeners[64];
static int listener_count;
static int event_code(const char *s){
    if(!strcmp(s,"DOMContentLoaded"))return 1;
    if(!strcmp(s,"load"))return 2;
    return 0;
}
static JSValue on_event(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    if(argc<2||!JS_IsFunction(c,argv[1]))return JS_UNDEFINED;
    const char *s=JS_ToCString(c,argv[0]);if(!s)return JS_EXCEPTION;
    int type=event_code(s);JS_FreeCString(c,s);
    if(!type)return JS_UNDEFINED;
    for(int i=0;i<listener_count;i++){
        Listener *l=&listeners[i];
        if(l->type==type&&JS_VALUE_GET_PTR(l->fn)==JS_VALUE_GET_PTR(argv[1])&&
           JS_IsObject(self)&&JS_VALUE_GET_PTR(l->target)==JS_VALUE_GET_PTR(self)){
            if(mode)l->type=0;
            return JS_UNDEFINED;
        }
    }
    if(mode)return JS_UNDEFINED;
    if(listener_count>=64)return JS_ThrowRangeError(c,"Too many listeners");
    listeners[listener_count++]=(Listener){JS_IsObject(self)?JS_DupValue(c,self):JS_GetGlobalObject(c),JS_DupValue(c,argv[1]),type};
    return JS_UNDEFINED;
}
static int jobs(JSContext *c,JSRuntime *rt){
    (void)c;
    for(int steps=0;JS_IsJobPending(rt);steps++){
        JSContext *pending=NULL;
        if(steps>1000||JS_ExecutePendingJob(rt,&pending)<0||interrupt(rt,NULL))return 1;
    }
    return 0;
}
static int emit_event(JSContext *c,JSRuntime *rt,JSValue global,JSValue doc,int type){
    int count=listener_count,failed=0;
    JSValue event=JS_NewObject(c);
    setstr(c,event,"type",type==1?"DOMContentLoaded":"load");
    JS_SetPropertyStr(c,event,"target",JS_DupValue(c,doc));
    for(int i=0;i<count&&!failed;i++){
        Listener *l=&listeners[i];if(l->type!=type)continue;
        JSValue result=JS_Call(c,l->fn,l->target,1,&event);
        failed=JS_IsException(result)||jobs(c,rt);
        JS_FreeValue(c,result);
    }
    if(type==2&&!failed){
        JSValue onload=JS_GetPropertyStr(c,global,"onload");
        if(JS_IsFunction(c,onload)){
            JSValue result=JS_Call(c,onload,global,1,&event);
            failed=JS_IsException(result)||jobs(c,rt);JS_FreeValue(c,result);
        }
        JS_FreeValue(c,onload);
        if(!failed&&*page.onload){
            JSValue handler=JS_Eval(c,page.onload,strlen(page.onload),"body-onload.js",JS_EVAL_TYPE_GLOBAL);
            failed=JS_IsException(handler)||jobs(c,rt);JS_FreeValue(c,handler);
        }
    }
    JS_FreeValue(c,event);return failed;
}
static int execute(JSContext *c,JSRuntime *rt){
    JSValue global=JS_GetGlobalObject(c),doc=JS_NewObject(c);
    if(JS_IsException(doc))return -1;
    JS_SetPropertyStr(c,global,"document",JS_DupValue(c,doc));
    JS_SetPropertyStr(c,global,"window",JS_DupValue(c,global));
    JS_SetPropertyStr(c,global,"self",JS_DupValue(c,global));
    JSValue navigator=JS_NewObject(c);
    JS_DefinePropertyValueStr(c,navigator,"userAgent",JS_NewString(c,page.agent),JS_PROP_ENUMERABLE);
    JS_SetPropertyStr(c,global,"navigator",navigator);
    setstr(c,doc,"title",page.title);setstr(c,doc,"readyState","loading");
    selectors(c,doc,1);method(c,doc,"createElement",create_element,1,0);method(c,doc,"createTextNode",create_element,1,1);
    method(c,doc,"addEventListener",on_event,2,0);method(c,doc,"removeEventListener",on_event,2,1);
    method(c,global,"addEventListener",on_event,2,0);method(c,global,"removeEventListener",on_event,2,1);
    int status=style_prototype(c);serial=page.count;
    for(unsigned i=0;i<page.count;i++){
        if(init_node(c,i)<0){status=1;break;}
        JNode *n=&page.nodes[i];JSValue o=elements[i];
        if(!strcmp(n->name,"body"))JS_SetPropertyStr(c,doc,"body",JS_DupValue(c,o));
        if(!strcmp(n->name,"html"))JS_SetPropertyStr(c,doc,"documentElement",JS_DupValue(c,o));
        if(!strcmp(n->name,"head"))JS_SetPropertyStr(c,doc,"head",JS_DupValue(c,o));
        if(*n->id){
            JSAtom id=JS_NewAtom(c,n->id);
            if(JS_HasProperty(c,global,id)==0)
                JS_DefinePropertyValue(c,global,id,JS_DupValue(c,o),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
            JS_FreeAtom(c,id);
        }
    }
    for(unsigned i=0;i<page.scripts&&!status;i++){
        JSValue value=JS_Eval(c,page.code+page.offsets[i],page.offsets[i+1]-page.offsets[i]-1,"inline.js",JS_EVAL_TYPE_GLOBAL);
        status=JS_IsException(value)||jobs(c,rt);
        JS_FreeValue(c,value);
    }
    if(!status){setstr(c,doc,"readyState","interactive");status=emit_event(c,rt,global,doc,1);}
    if(!status){setstr(c,doc,"readyState","complete");status=emit_event(c,rt,global,doc,2);}
    if(!status)status=collect(c,doc);
    for(int i=0;i<listener_count;i++){JS_FreeValue(c,listeners[i].target);JS_FreeValue(c,listeners[i].fn);}
    for(unsigned i=0;i<page.count;i++)JS_FreeValue(c,elements[i]);
    JS_FreeValue(c,style_proto);JS_FreeValue(c,doc);JS_FreeValue(c,global);return status;
}
int main(void){
    const struct rlimit cpu={1,1},mem={96u*1024*1024,96u*1024*1024},core={0,0};
    if(setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem)||setrlimit(RLIMIT_CORE,&core))return 9;
    alarm(2);
    if(transfer(&page,sizeof page,0)||page.abi!=SCRIPT_ABI||page.count>NODES||page.scripts>SCRIPT_LIMIT||page.offsets[0]!=0)return 2;
    for(unsigned i=0;i<page.scripts;i++)if(page.offsets[i+1]<=page.offsets[i]||page.offsets[i+1]>PROGRAM||
        page.code[page.offsets[i+1]-1]!=0)return 2;
    if(page.title[TITLE-1]||page.agent[512]||page.onload[1023])return 2;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];
        for(unsigned k=0;k<EXTRA_ATTRS;k++)if(n->attrs[k].name[47]||n->attrs[k].value[191])return 2;
        if(n->name[63]||n->id[127]||n->media[127]||n->classes[255]||n->style[INLINE_CSS-1]||n->text[TEXT-1])return 2;
    }
    JSRuntime *rt=JS_NewRuntime();if(!rt)return 3;
    JS_SetCanBlock(rt,0);
    JS_SetMemoryLimit(rt,16u*1024*1024);JS_SetMaxStackSize(rt,384u*1024);
    JSContext *c=JS_NewContext(rt);if(!c)return 3;
    if(clock_gettime(CLOCK_MONOTONIC,&start)||protect())return 9;
    JS_SetInterruptHandler(rt,interrupt,NULL);
    int status=execute(c,rt);
    JS_FreeContext(c);JS_FreeRuntime(rt);
    if(status)return 4;
    return transfer(&page,sizeof page,1)?5:0;
}
