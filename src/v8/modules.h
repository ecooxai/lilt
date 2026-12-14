#ifndef LILT_V8_MODULES_H
#define LILT_V8_MODULES_H
#include "call.h"
/* Only resolve through Lilt's pre-authorized in-memory module list. V8
 * receives no URL loader, shell, Node module resolver, or ambient fetch. */
typedef struct {
    V module,meta,promise;
    char *name;
    int id;
} JSModuleDef;
static JSModuleDef v8_modules[SCRIPT_LIMIT];
static unsigned v8_module_count;
static char *(*v8_normalize)(JSContext*,const char*,const char*,void*);
static JSModuleDef *(*v8_load)(JSContext*,const char*,void*,JSValueConst);
static JSModuleDef *v8_lookup(V module){
    if(!module)return NULL;
    int id=v8__Module__ScriptId(module);
    for(unsigned j=0;j<v8_module_count;j++)if(v8_modules[j].id==id)return &v8_modules[j];
    return NULL;
}
#define JS_VALUE_GET_PTR(v) v8_lookup(v)
static JSValue JS_GetImportMeta(JSContext *c,JSModuleDef *m){
    return m?JS_DupValue(c,m->meta):JS_EXCEPTION;
}
static JSValue JS_Eval(JSContext *c,const char *buf,size_t length,const char *url,int flags){
    V8_SCOPE;V8ScriptOrigin origin;
    int module=(flags&JS_EVAL_TYPE_MODULE)!=0;
    V src=v8_str(buf,length),name=v8_key(url);
    if(!src||!name){v8_done(&vs);return JS_ThrowRangeError(c,"Invalid script length");}
    v8__ScriptOrigin__CONSTRUCT(&origin,name,0,0,false,-1,NULL,false,false,module,NULL);
    if(!module){
        V script=v8__Script__Compile(V8CTX,src,&origin);
        c->pending=1;V8_RETURN(script?v8__Script__Run(script,V8CTX):NULL);
    }
    if(v8_module_count==SCRIPT_LIMIT){v8_done(&vs);return JS_ThrowRangeError(c,"Module budget exceeded");}
    V8Source source;
    v8__ScriptCompiler__Source__CONSTRUCT(&source,src,&origin,NULL);
    V mod=v8__ScriptCompiler__CompileModule(V8ISO,&source,0,0);
    v8__ScriptCompiler__Source__DESTRUCT(&source);
    if(!mod){v8_done(&vs);return JS_EXCEPTION;}
    JSModuleDef *m=&v8_modules[v8_module_count++];
    m->id=v8__Module__ScriptId(mod);m->name=js_strdup(c,url);
    m->module=v8__Global__New(V8ISO,mod);m->meta=JS_NewObjectProto(c,JS_NULL);
    if(v8_done(&vs)||!m->name||JS_IsException(m->meta))return JS_EXCEPTION;
    return JS_DupValue(c,m->module);
}
static JSModuleDef *v8_fetch_module(const char *base,const char *spec){
    if(!v8_normalize||!v8_load||!base||!spec)return NULL;
    char *name=v8_normalize(&vm,base,spec,NULL);if(!name)return NULL;
    JSModuleDef *result=NULL;
    for(unsigned i=0;i<v8_module_count;i++)
        if(v8_modules[i].name&&!strcmp(name,v8_modules[i].name)){result=&v8_modules[i];break;}
    if(!result)result=v8_load(&vm,name,NULL,JS_UNDEFINED);
    free(name);return result;
}
static JSModuleDef *v8_import_name(const char *base,V spec,V attrs){
    if(!base||!spec||!v8__Value__IsString(spec)||(attrs&&v8__FixedArray__Length(attrs))){
        JS_ThrowTypeError(&vm,"Invalid module attributes");return NULL;
    }
    size_t n=0;const char *s=JS_ToCStringLen(&vm,&n,spec);if(!s)return NULL;
    JSModuleDef *m=NULL;
    if(n!=strlen(s))JS_ThrowTypeError(&vm,"Invalid module specifier");
    else m=v8_fetch_module(base,s);
    JS_FreeCString(&vm,s);return m;
}
static V v8_resolve_module(V ctx,V spec,V attrs,V ref){
    (void)ctx;
    JSModuleDef *parent=v8_lookup(ref);
    JSModuleDef *m=v8_import_name(parent?parent->name:NULL,spec,attrs);
    if(!m){v8_throw_back(&vm);return NULL;}
    return v8__Local__New(V8ISO,m->module);
}
static JSValue v8_evaluate_module(JSModuleDef *m){
    if(!m)return JS_EXCEPTION;
    if(m->promise)return JS_DupValue(&vm,m->promise);
    V8_SCOPE;
    if(v8__Module__GetStatus(m->module)==0&&
       v8__Module__InstantiateModule(m->module,V8CTX,v8_resolve_module,NULL)!=1){
        v8_done(&vs);return JS_EXCEPTION;
    }
    vm.pending=1;
    JSValue promise=v8_return(&vs,v8__Module__Evaluate(m->module,V8CTX));
    if(!JS_IsException(promise))m->promise=JS_DupValue(&vm,promise);
    return promise;
}
static JSValue JS_EvalFunction(JSContext *c,JSValue compiled){
    JSModuleDef *m=v8_lookup(compiled);JS_FreeValue(c,compiled);return v8_evaluate_module(m);
}
static JSValue JS_LoadModule(JSContext *c,const char *base,const char *spec){
    (void)c;return v8_evaluate_module(v8_fetch_module(base,spec));
}
static void v8_import_meta(V ctx,V module,V out){
    (void)ctx;JSModuleDef *m=v8_lookup(module);
    if(!m){JS_ThrowTypeError(&vm,"Unrecognized module");v8_throw_back(&vm);return;}
    const char *keys[]={"url","resolve"};
    for(unsigned i=0;i<2;i++){
        V k=v8_key(keys[i]);V val=v8__Object__Get(m->meta,V8CTX,k);
        if(!val||v8__Object__DefineOwnProperty(out,V8CTX,k,val,0)!=1)return;
    }
}
static JSValue v8_namespace(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode,JSValue *bound){
    (void)self;(void)argc;(void)argv;(void)mode;return JS_DupValue(c,bound[0]);
}
static V v8_dynamic_import(V ctx,V host,V resource,V spec,V attrs){
    (void)ctx;(void)host;
    const char *base=resource&&v8__Value__IsString(resource)?JS_ToCString(&vm,resource):NULL;
    JSModuleDef *m=v8_import_name(base,spec,attrs);JS_FreeCString(&vm,base);
    JSValue task=v8_evaluate_module(m);
    if(JS_IsException(task)){
        V resolver=v8__Promise__Resolver__New(V8CTX);V error=JS_GetException(&vm);
        if(!resolver)return NULL;
        v8__Promise__Resolver__Reject(resolver,V8CTX,raw(error));JS_FreeValue(&vm,error);
        return v8__Promise__Resolver__GetPromise(resolver);
    }
    V ns=v8__Module__GetModuleNamespace(m->module);
    JSValue then=JS_NewCFunctionData(&vm,v8_namespace,1,0,1,&ns);
    V result=JS_IsException(then)?NULL:v8__Promise__Then(task,V8CTX,then);
    JS_FreeValue(&vm,task);JS_FreeValue(&vm,then);
    if(!result&&JS_IsException(then))v8_throw_back(&vm);
    return result;
}
static void JS_SetModuleLoaderFunc2(JSRuntime *rt,
    char *(*normalize)(JSContext*,const char*,const char*,void*),
    JSModuleDef *(*load)(JSContext*,const char*,void*,JSValueConst),
    int (*attributes)(JSContext*,void*,JSValueConst),void *opaque){
    (void)rt;(void)attributes;(void)opaque;
    v8_normalize=normalize;v8_load=load;
    v8__Isolate__SetHostInitializeImportMetaObjectCallback(V8ISO,v8_import_meta);
    v8__Isolate__SetHostImportModuleDynamicallyCallback(V8ISO,v8_dynamic_import);
}
#endif
