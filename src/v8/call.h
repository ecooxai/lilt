#ifndef LILT_V8_CALL_H
#define LILT_V8_CALL_H
#include "object.h"
/* No C pointer or external handle appears in page-readable data. Function
 * callback data contains only a checked realm-local integer. */
static void v8_throw_back(JSContext *c){
    JSValue error=JS_GetException(c);
    V exception=JS_IsException(error)?v8__Exception__Error(v8_key("Lilt binding failed")):raw(error);
    v8__Isolate__ThrowException(V8ISO,exception);
    JS_FreeValue(c,error);
}
static void v8_callback(V info){
    JSContext *c=&vm;
    V data=v8__FunctionCallbackInfo__Data(info);
    int j=data&&v8__Value__IsInt32(data)?(int)v8__Integer__Value(data):-1;
    if(j<0||j>=vm.hook_count){JS_ThrowTypeError(c,"Invalid native binding");v8_throw_back(c);return;}
    V8Hook *h=&vm.hooks[j];
    if(h->job){
        JSValue ret=h->job(c,h->argc,h->args);
        if(JS_IsException(ret))vm.checkpoint_failed=1;
        for(int i=0;i<h->argc;i++)JS_FreeValue(c,h->args[i]);
        h->argc=0;JS_FreeValue(c,ret);return;
    }
    int n=v8__FunctionCallbackInfo__Length(info);
    if(n<0||n>4096){
        JS_ThrowRangeError(c,"Too many arguments");v8_throw_back(c);return;
    }
    if(h->construct&&!v8__FunctionCallbackInfo__IsConstructCall(info)){
        JS_ThrowTypeError(c,"Constructor requires new");v8_throw_back(c);return;
    }
    JSValue small[12]={0},*args=n>12?js_mallocz(c,(size_t)n*sizeof(*args)):small;
    if(!args){v8_throw_back(c);return;}
    for(int i=0;i<n;i++)args[i]=keep(v8__FunctionCallbackInfo__Get(info,i));
    JSValue self=keep(h->construct?v8__FunctionCallbackInfo__NewTarget(info):
                                    v8__FunctionCallbackInfo__This(info));
    JSValue result=h->bound?h->bound(c,self,n,args,h->mode,h->args):
                            h->magic(c,self,n,args,h->mode);
    if(JS_IsException(result))v8_throw_back(c);
    else{
        V slot=v8__FunctionCallbackInfo__GetReturnValue(info);
        v8__ReturnValue__Value__Set(&slot,raw(result));
    }
    JS_FreeValue(c,result);JS_FreeValue(c,self);
    for(int i=0;i<n;i++)JS_FreeValue(c,args[i]);
    if(args!=small)free(args);
}
static JSValue v8_function(JSContext *c,const char *name,int length,V8Hook desc,JSValueConst *data){
    if(c->hook_count>=V8_CALLBACKS||desc.argc<0||desc.argc>3)
        return JS_ThrowRangeError(c,"Native callback budget exceeded");
    int j=c->hook_count++;
    V8Hook *hook=&c->hooks[j];*hook=desc;
    for(int i=0;i<hook->argc;i++)hook->args[i]=JS_DupValue(c,data[i]);
    V8_SCOPE;
    V fn=v8__Function__New(V8CTX,v8_callback,v8__Integer__New(V8ISO,j),length,hook->construct,0);
    if(name&&fn)v8__Function__SetName(fn,v8_key(name));
    V8_RETURN(fn);
}
/* Unbound DOM callbacks do not own a receiver. Reuse the same native
 * function for each Web IDL member, rather than materializing a separate
 * V8 API template and dispatch-table entry on every DOM node. */
typedef struct {
    JSCFunctionMagic *fn;
    int length,mode;
    JSValue handle;
    char *name;
    unsigned next;
} V8Member;
static V8Member v8_members[2048];
static unsigned v8_member_slots[256],v8_member_count;
static JSValue JS_NewCFunctionMagic(JSContext *c,JSCFunctionMagic *fn,const char *name,int len,int kind,int mode){
    unsigned bucket=((unsigned)mode*13u+(unsigned)len)&255;
    for(const unsigned char *p=(const unsigned char*)name;p&&*p;p++)bucket=(bucket*33u+*p)&255;
    if(kind==JS_CFUNC_generic_magic&&name){
        for(unsigned i=v8_member_slots[bucket];i;i=v8_members[i].next){
            V8Member *m=&v8_members[i];
            if(m->fn==fn&&m->length==len&&m->mode==mode&&!strcmp(m->name,name))
                return JS_DupValue(c,m->handle);
        }
    }
    JSValue value=v8_function(c,name,len,(V8Hook){.magic=fn,.mode=mode,.construct=kind==JS_CFUNC_constructor_magic},NULL);
    if(!JS_IsException(value)&&kind==JS_CFUNC_generic_magic&&name&&v8_member_count+1<2048){
        char *key=js_strdup(c,name);
        if(!key){JS_FreeValue(c,value);return JS_EXCEPTION;}
        v8_members[++v8_member_count]=(V8Member){fn,len,mode,JS_DupValue(c,value),key,v8_member_slots[bucket]};
        v8_member_slots[bucket]=v8_member_count;
    }
    return value;
}
static JSValue JS_NewCFunctionData(JSContext *c,JSCFunctionData *fn,int len,int mode,int n,JSValueConst *args){
    return v8_function(c,NULL,len,(V8Hook){.bound=fn,.mode=mode,.argc=n},args);
}
static JSValue v8_call(JSContext *c,JSValueConst fn,JSValueConst self,int n,JSValueConst *args,int ctor){
    if(ctor?!JS_IsConstructor(c,fn):!JS_IsFunction(c,fn))return JS_ThrowTypeError(c,"Not callable");
    if(n<0||n>4096)return JS_ThrowRangeError(c,"Too many call arguments");
    V small[12],*params=n>12?js_malloc(c,(size_t)n*sizeof(V)):small;
    if(!params)return JS_EXCEPTION;
    for(int i=0;i<n;i++)params[i]=raw(args[i]);
    V8_SCOPE;c->pending=1;
    V result=ctor?v8__Object__CallAsConstructor(fn,V8CTX,n,params):
                  v8__Object__CallAsFunction(fn,V8CTX,raw(self),n,params);
    if(params!=small)free(params);
    V8_RETURN(result);
}
#define JS_Call(c,f,o,n,a) v8_call(c,f,o,n,a,0)
#define JS_CallConstructor(c,f,n,a) v8_call(c,f,JS_UNDEFINED,n,a,1)
static JSValue v8_settle(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int failed,JSValue *bound){
    (void)self;V value=argc?raw(argv[0]):raw(JS_UNDEFINED);
    V8_SCOPE;c->pending=1;
    int rc=failed?v8__Promise__Resolver__Reject(bound[0],V8CTX,value):
                  v8__Promise__Resolver__Resolve(bound[0],V8CTX,value);
    return v8_done(&vs)||rc==2?JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue JS_NewPromiseCapability(JSContext *c,JSValue *functions){
    V8_SCOPE;
    V resolver=v8__Promise__Resolver__New(V8CTX);
    if(!resolver){v8_done(&vs);return JS_EXCEPTION;}
    functions[0]=JS_NewCFunctionData(c,v8_settle,1,0,1,&resolver);
    functions[1]=JS_NewCFunctionData(c,v8_settle,1,1,1,&resolver);
    if(JS_IsException(functions[0])||JS_IsException(functions[1])){
        JS_FreeValue(c,functions[0]);JS_FreeValue(c,functions[1]);v8_done(&vs);return JS_EXCEPTION;
    }
    V8_RETURN(v8__Promise__Resolver__GetPromise(resolver));
}
static int JS_PromiseState(JSContext *c,JSValueConst promise){
    (void)c;return JS_IsObject(promise)&&v8__Value__IsPromise(promise)?v8__Promise__State(promise):-1;
}
static int JS_EnqueueJob(JSContext *c,JSJobFunc *job,int argc,JSValueConst *argv){
    JSValue fn=v8_function(c,NULL,0,(V8Hook){.job=job,.argc=argc},argv);
    if(JS_IsException(fn))return -1;
    c->pending=1;v8__Isolate__EnqueueMicrotask(V8ISO,fn);JS_FreeValue(c,fn);return 0;
}
static int JS_IsJobPending(JSRuntime *r){return r->pending;}
static int JS_ExecutePendingJob(JSRuntime *r,JSContext **out){
    *out=r;r->pending=0;r->checkpoint_failed=0;
    V8_SCOPE;v8__Isolate__PerformMicrotaskCheckpoint(V8ISO);
    return v8_done(&vs)||r->checkpoint_failed?-1:1;
}
static JSValue JS_NewArrayBufferCopy(JSContext *c,const uint8_t *buf,size_t len){
    if(len>16u*1024*1024)return JS_ThrowRangeError(c,"ArrayBuffer budget exceeded");
    V8_SCOPE;
    V v=v8__ArrayBuffer__New__with_byte_length(V8ISO,len);
    if(v&&len)memcpy(v8__ArrayBuffer__Data(v),buf,len);
    V8_RETURN(v);
}
static uint8_t *JS_GetArrayBuffer(JSContext *c,size_t *length,JSValueConst v){
    static uint8_t empty;
    if(!V8_OWNED(v)||!v8__Value__IsArrayBuffer(v)||v8__ArrayBuffer__WasDetached(v)){
        JS_ThrowTypeError(c,"Expected a live ArrayBuffer");return NULL;
    }
    *length=v8__ArrayBuffer__ByteLength(v);
    return *length?v8__ArrayBuffer__Data(v):&empty;
}
static JSValue JS_GetTypedArrayBuffer(JSContext *c,JSValueConst v,size_t *off,size_t *length,size_t *step){
    if(!V8_OWNED(v)||!v8__Value__IsTypedArray(v))return JS_ThrowTypeError(c,"Expected a typed array");
    V8_SCOPE;
    V buffer=v8__ArrayBufferView__Buffer(v);
    if(!buffer||!v8__Value__IsArrayBuffer(buffer)||v8__ArrayBuffer__WasDetached(buffer)){
        v8_done(&vs);return JS_ThrowTypeError(c,"Detached or shared buffer");
    }
    if(off)*off=v8__ArrayBufferView__ByteOffset(v);
    if(length)*length=v8__ArrayBufferView__ByteLength(v);
    if(step)*step=v8__Value__IsInt16Array(v)||v8__Value__IsUint16Array(v)||v8__Value__IsFloat16Array(v)?2:
        v8__Value__IsInt32Array(v)||v8__Value__IsUint32Array(v)||v8__Value__IsFloat32Array(v)?4:
        v8__Value__IsFloat64Array(v)||v8__Value__IsBigInt64Array(v)||v8__Value__IsBigUint64Array(v)?8:1;
    V8_RETURN(buffer);
}
static JSValue JS_ParseJSON(JSContext *c,const char *buf,size_t n,const char *name){
    (void)c;(void)name;V8_SCOPE;V s=v8_str(buf,n);V8_RETURN(s?v8__JSON__Parse(V8CTX,s):NULL);
}
static JSValue JS_JSONStringify(JSContext *c,JSValueConst v,JSValueConst replacer,JSValueConst space){
    if(!JS_IsUndefined(replacer)||!JS_IsUndefined(space))return JS_ThrowTypeError(c,"Unsupported JSON conversion");
    V8_SCOPE;V result=v8__JSON__Stringify(V8CTX,raw(v));
    if(!result&&!v8__TryCatch__HasCaught(vs.tc)){v8_done(&vs);return JS_UNDEFINED;}
    V8_RETURN(result);
}
#endif
