#ifndef LILT_V8_RUNTIME_H
#define LILT_V8_RUNTIME_H
#include "call.h"
#include <sys/resource.h>
#include "modules.h"
extern void udata_setCommonData_78(const void *,int *);
extern const unsigned char _binary_icudata_start[];
static int v8_limits(int resource,rlim_t wanted){
    struct rlimit lim;
    if(getrlimit(resource,&lim))return -1;
    if(lim.rlim_max>wanted)lim.rlim_max=wanted;
    if(lim.rlim_cur>lim.rlim_max)lim.rlim_cur=lim.rlim_max;
    return setrlimit(resource,&lim);
}
static int v8_before_input(void){
    /* CppGC reserves a large, inaccessible virtual address range, not
     * physical memory. Limit writable data independently throughout. No
     * page bytes, JS callbacks, script sources or inherited environment
     * are used before the regular Linux worker filter is installed. */
    const rlim_t budget=96u*1024*1024;
    if(v8_limits(RLIMIT_CORE,0)||v8_limits(RLIMIT_CPU,1)||v8_limits(RLIMIT_DATA,budget)||
       v8_limits(RLIMIT_AS,UINT64_C(64)*1024*1024*1024))return -1;
    if(strcmp(v8__V8__GetVersion(),"15.8.62.23-rusty")||
       v8__Isolate__CreateParams__SIZEOF()!=sizeof(V8Params))return -1;
    int icu_error=0;
    udata_setCommonData_78(_binary_icudata_start,&icu_error);
    if(icu_error>0)return -1;
    static const char flags[]="--jitless --single-threaded --max-old-space-size=14 --max-semi-space-size=1 --stack-size=384";
    v8__V8__SetFlagsFromString(flags,sizeof flags-1);
    V platform=v8__Platform__NewSingleThreadedDefaultPlatform(false);
    if(!platform)return -1;
    v8__V8__InitializePlatform(platform);v8__V8__Initialize();
    V8Params params;v8__Isolate__CreateParams__CONSTRUCT(&params);
    params.allocator=v8__ArrayBuffer__Allocator__NewDefaultAllocator();params.wait=false;
    if(!params.allocator)return -1;
    V8ISO=v8__Isolate__New(&params);
    if(!V8ISO)return -1;
    v8__Isolate__Enter(V8ISO);
    v8__HandleScope__CONSTRUCT(vm.handles,V8ISO);
    v8__Isolate__SetMicrotasksPolicy(V8ISO,0); /* explicit */
    v8__Isolate__SetAllowAtomicsWait(V8ISO,false);
    V8CTX=v8__Context__New(V8ISO,NULL,NULL,NULL);
    if(!V8CTX)return -1;
    v8__Context__Enter(V8CTX);
#if defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER)
    v8__Context__AllowCodeGenerationFromStrings(V8CTX,false);
#endif
    vm.base[0]=v8__Undefined(V8ISO);vm.base[1]=v8__Null(V8ISO);
    vm.base[2]=v8__Boolean__New(V8ISO,true);vm.base[3]=v8__Boolean__New(V8ISO,false);
    /* Pin the intrinsic before exposing the realm. The embedding helper
     * JSON::Stringify coerces an undefined result into the text "undefined";
     * response bodies need the language API's actual undefined instead. */
    V global=v8__Context__Global(V8CTX);
    V json=v8__Object__Get(global,V8CTX,v8_key("JSON"));
    if(!json)return -1;
    vm.stringify=v8__Object__Get(json,V8CTX,v8_key("stringify"));
    if(!vm.stringify||!v8__Value__IsFunction(vm.stringify))return -1;
    vm.class_count=3;
#ifdef LILT_V8_OBSERVER
    /* No procfs in the private mount namespace. The parent independently
     * checks inaccessible reservations and usable AS before sending data. */
    if(v8_limits(RLIMIT_AS,UINT64_C(17240)*1024*1024))return -1;
#else
    FILE *fp=fopen("/proc/self/statm","r");
    if(!fp)return -1;
    unsigned long pages=0;long page_size=sysconf(_SC_PAGESIZE);
    int rc=fscanf(fp,"%lu",&pages);fclose(fp);
    if(rc!=1||page_size<1||!pages||pages>UINT64_C(24)*1024*1024*1024/(unsigned long)page_size||
       v8_limits(RLIMIT_AS,pages*(rlim_t)page_size+budget))return -1;
#endif
    return 0;
}
static JSRuntime *JS_NewRuntime(void){return &vm;}
static JSContext *JS_NewContext(JSRuntime *rt){return rt;}
static void JS_SetInterruptHandler(JSRuntime *r,int (*cb)(JSRuntime *,void *),void *arg){
    r->interrupt=cb;r->interrupt_arg=arg;
}
static void JS_FreeContext(JSContext *c){
    /* This worker always exits after a single document. Explicitly release
     * native payloads and defer VM destruction to process exit; V8 shutdown
     * can create platform tasks that are not permitted under seccomp. */
    for(int j=c->native_count;j>0;j--){
        V8Native *n=&c->native[j];JSClassDef *cls=&c->classes[n->cls];
        if(n->data&&cls->finalizer)cls->finalizer(c,n->handle);
        n->data=NULL;
    }
    for(int j=1;j<=c->native_count;j++)JS_FreeValue(c,c->native[j].handle);
    for(int j=0;j<c->hook_count;j++)
        for(int k=0;k<c->hooks[j].argc;k++)JS_FreeValue(c,c->hooks[j].args[k]);
    for(int j=0;j<V8_CLASS_COUNT;j++)JS_FreeValue(c,c->prototypes[j]);
    JS_FreeValue(c,c->thrown);
}
static void JS_FreeRuntime(JSRuntime *rt){(void)rt;}
#endif
