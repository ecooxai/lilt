/* Separate QuickJS process. Never links the QuickJS OS or std modules.
 * The parent only submits explicitly enabled local-script pages. */
#define _GNU_SOURCE
#include "script_wire.h"
#include "quickjs.h"
#include <errno.h>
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
static JSValue find_node(JSContext *ctx, JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;
    if(argc<1)return JS_ThrowTypeError(ctx,"Expected a selector");
    const char *s=JS_ToCString(ctx,argv[0]);if(!s)return JS_EXCEPTION;
    JSValue result=mode==2?JS_NewArray(ctx):JS_NULL;unsigned idx=0;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];
        int yes=mode==0?*s&&!strcmp(s,n->id):(*s=='#'?s[1]&&!strcmp(s+1,n->id):
            *s=='.'?has_class(n->classes,s+1):!strcasecmp(s,n->name)||!strcmp(s,"*"));
        if(yes){
            if(mode==2)JS_SetPropertyUint32(ctx,result,idx++,JS_DupValue(ctx,elements[i]));
            else {result=JS_DupValue(ctx,elements[i]);break;}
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
static int collect(JSContext *c,JSValue doc){
    if(property(c,doc,"title",page.title,TITLE)<0)return -1;
    static const char *names[][2]={
        {"color","color"},{"background","background"},{"backgroundColor","background-color"},
        {"fontSize","font-size"},{"display","display"},{"width","width"},{"height","height"},
        {"margin","margin"},{"padding","padding"},{"border","border"},{"fontWeight","font-weight"}
    };
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];JSValue o=elements[i];
        if(property(c,o,"textContent",n->text,TEXT)<0)return -1;
        if(property(c,o,"innerText",n->text,TEXT)<0)return -1;
        if(property(c,o,"className",n->classes,sizeof n->classes)<0)return -1;
        JSValue style=JS_GetPropertyStr(c,o,"style");
        if(JS_IsException(style))return -1;
        if(JS_IsObject(style)){
            if(property(c,style,"cssText",n->style,INLINE_CSS)<0){JS_FreeValue(c,style);return -1;}
            for(unsigned k=0;k<sizeof names/sizeof *names;k++){
                char value[128];int found=property(c,style,names[k][0],value,sizeof value);
                if(found<0){JS_FreeValue(c,style);return -1;}
                if(!found)continue;
                size_t used=strlen(n->style);
                int added=snprintf(n->style+used,INLINE_CSS-used,";%s:%s",names[k][1],value);
                if(added<0||(size_t)added>=INLINE_CSS-used){JS_FreeValue(c,style);return -1;}
            }
        }
        JS_FreeValue(c,style);
    }
    return 0;
}
static int execute(JSContext *c,JSRuntime *rt){
    JSValue global=JS_GetGlobalObject(c),doc=JS_NewObject(c);
    if(JS_IsException(doc))return -1;
    JS_SetPropertyStr(c,global,"document",JS_DupValue(c,doc));
    JS_SetPropertyStr(c,global,"window",JS_DupValue(c,global));
    JSValue navigator=JS_NewObject(c);
    JS_DefinePropertyValueStr(c,navigator,"userAgent",JS_NewString(c,page.agent),JS_PROP_ENUMERABLE);
    JS_SetPropertyStr(c,global,"navigator",navigator);
    setstr(c,doc,"title",page.title);
    static const char *methods[]={"getElementById","querySelector","querySelectorAll"};
    for(int i=0;i<3;i++){
        JS_SetPropertyStr(c,doc,methods[i],JS_NewCFunctionMagic(c,find_node,methods[i],1,JS_CFUNC_generic_magic,i));
    }
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];JSValue o=elements[i]=JS_NewObject(c);
        setstr(c,o,"id",n->id);setstr(c,o,"className",n->classes);setstr(c,o,"textContent",n->text);
        char upper[64];for(size_t j=0;j<sizeof upper;j++)upper[j]=n->name[j]>='a'&&n->name[j]<='z'?n->name[j]-32:n->name[j];
        setstr(c,o,"tagName",upper);
        JSValue style=JS_NewObject(c);setstr(c,style,"cssText",n->style);
        JS_SetPropertyStr(c,o,"style",style);
        if(!strcmp(n->name,"body"))JS_SetPropertyStr(c,doc,"body",JS_DupValue(c,o));
        if(!strcmp(n->name,"html"))JS_SetPropertyStr(c,doc,"documentElement",JS_DupValue(c,o));
    }
    int status=0;
    for(unsigned i=0;i<page.scripts;i++){
        JSValue value=JS_Eval(c,page.code+page.offsets[i],page.offsets[i+1]-page.offsets[i]-1,"inline.js",JS_EVAL_TYPE_GLOBAL);
        if(JS_IsException(value)){status=1;break;}
        JS_FreeValue(c,value);
        for(int steps=0;JS_IsJobPending(rt);steps++){
            JSContext *pending=NULL;
            if(steps>1000||JS_ExecutePendingJob(rt,&pending)<0||interrupt(rt,NULL)){status=1;break;}
        }
        if(status)break;
    }
    if(!status)status=collect(c,doc);
    for(unsigned i=0;i<page.count;i++)JS_FreeValue(c,elements[i]);
    JS_FreeValue(c,doc);JS_FreeValue(c,global);return status;
}
int main(void){
    const struct rlimit cpu={1,1},mem={96u*1024*1024,96u*1024*1024},core={0,0};
    if(setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem)||setrlimit(RLIMIT_CORE,&core))return 9;
    alarm(2);
    if(transfer(&page,sizeof page,0)||page.count>NODES||page.scripts>SCRIPT_LIMIT||page.offsets[0]!=0)return 2;
    for(unsigned i=0;i<page.scripts;i++)if(page.offsets[i+1]<=page.offsets[i]||page.offsets[i+1]>PROGRAM||
        page.code[page.offsets[i+1]-1]!=0)return 2;
    if(page.title[TITLE-1]||page.agent[512])return 2;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];
        if(n->name[63]||n->id[127]||n->classes[255]||n->style[INLINE_CSS-1]||n->text[TEXT-1])return 2;
    }
    JSRuntime *rt=JS_NewRuntime();if(!rt)return 3;
    JS_SetMemoryLimit(rt,16u*1024*1024);JS_SetMaxStackSize(rt,384u*1024);
    JSContext *c=JS_NewContext(rt);if(!c)return 3;
    if(clock_gettime(CLOCK_MONOTONIC,&start)||protect())return 9;
    JS_SetInterruptHandler(rt,interrupt,NULL);
    int status=execute(c,rt);
    JS_FreeContext(c);JS_FreeRuntime(rt);
    if(status)return 4;
    return transfer(&page,sizeof page,1)?5:0;
}

