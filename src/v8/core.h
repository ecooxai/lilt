#ifndef LILT_V8_CORE_H
#define LILT_V8_CORE_H
/*
 * Lilt ECMAScript bridge. This single-document process has one isolate,
 * no host shell or platform event loop, and no direct device or file APIs.
 * Owned JSValues are V8 persistent handles. Callback arguments are borrowed,
 * just as in Lilt's original C interpreter. Only the worker links V8.
 */
#include "abi.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef V JSValue;
typedef V JSValueConst;
typedef V JSAtom;
#define JS_ATOM_NULL JS_EXCEPTION
typedef uint32_t JSClassID;
typedef struct V8Realm JSRuntime;
typedef struct V8Realm JSContext;
typedef void JS_MarkFunc(JSRuntime *,V);
typedef JSValue JSCFunctionMagic(JSContext *,JSValueConst,int,JSValueConst *,int);
typedef JSValue JSCFunctionData(JSContext *,JSValueConst,int,JSValueConst *,int,JSValue *);
typedef JSValue JSJobFunc(JSContext *,int,JSValueConst *);
typedef struct { const char *class_name; void (*finalizer)(JSRuntime *, JSValue);
    void (*gc_mark)(JSRuntime *,JSValueConst,JS_MarkFunc *); } JSClassDef;
typedef struct { JSValue value,getter,setter; int flags; } JSPropertyDescriptor;
typedef struct { JSAtom atom; int is_enumerable; } JSPropertyEnum;
enum { JS_PROP_CONFIGURABLE=1, JS_PROP_WRITABLE=2, JS_PROP_ENUMERABLE=4, JS_PROP_C_W_E=7, JS_PROP_GETSET=16 };
enum { JS_GPN_STRING_MASK=1, JS_GPN_SYMBOL_MASK=2, JS_GPN_ENUM_ONLY=4 };
enum { JS_CFUNC_generic_magic, JS_CFUNC_constructor_magic };
enum { JS_PROMISE_FULFILLED=1, JS_EVAL_TYPE_GLOBAL=0, JS_EVAL_TYPE_MODULE=1, JS_EVAL_FLAG_COMPILE_ONLY=2 };
#define JS_UNDEFINED ((V)0)
#define JS_NULL ((V)1)
#define JS_TRUE ((V)2)
#define JS_FALSE ((V)3)
#define JS_EXCEPTION ((V)4)
#define JS_IsUndefined(v) ((v)==JS_UNDEFINED)
#define JS_IsException(v) ((v)==JS_EXCEPTION)
#define JS_IsNull(v) ((v)==JS_NULL)
#define JS_VALUE_GET_INT(v) ((int32_t)v8__Integer__Value(v))
#define V8_OWNED(x) ((uintptr_t)(x)>4)
#define V8_NATIVE_SLOTS 8192
#define V8_CALLBACKS 32768
#define V8_CLASS_COUNT 64
#define V8_HASH_BUCKETS 2048
typedef struct {
    JSValue handle;
    JSClassID cls;
    void *data;
    int next;
} V8Native;
typedef struct {
    JSCFunctionMagic *magic;
    JSCFunctionData *bound;
    JSJobFunc *job;
    int mode,argc,construct;
    JSValue args[3];
} V8Hook;
struct V8Realm {
    V isolate,context,base[4],stringify;
    uintptr_t handles[3];
    JSValue thrown;
    int exception_pending;
    int pending,checkpoint_failed;
    int (*interrupt)(JSRuntime *,void *);
    void *interrupt_arg;
    JSClassID class_count;
    JSClassDef classes[V8_CLASS_COUNT];
    JSValue prototypes[V8_CLASS_COUNT];
    int buckets[V8_HASH_BUCKETS],native_count,hook_count;
    V8Native native[V8_NATIVE_SLOTS];
    V8Hook hooks[V8_CALLBACKS];
};
static struct V8Realm vm;
#define V8ISO (vm.isolate)
#define V8CTX (vm.context)

static V raw(JSValue v){
    if(V8_OWNED(v))return v;
    return vm.base[(uintptr_t)v<4?(uintptr_t)v:0];
}
static JSValue keep(V v){
    if(!v)return JS_EXCEPTION;
    if(v8__Value__IsUndefined(v))return JS_UNDEFINED;
    if(v8__Value__IsNull(v))return JS_NULL;
    if(v8__Value__IsTrue(v))return JS_TRUE;
    if(v8__Value__IsFalse(v))return JS_FALSE;
    return v8__Global__New(V8ISO,v);
}
static inline JSValue JS_DupValue(JSContext *c,JSValueConst v){
    (void)c;return V8_OWNED(v)?v8__Global__New(V8ISO,v):v;
}
static inline void JS_FreeValue(JSContext *c,JSValue v){
    (void)c;if(V8_OWNED(v))v8__Global__Reset(v);
}
#define JS_FreeValueRT JS_FreeValue
#define JS_FreeAtom JS_FreeValue
static inline JSRuntime *JS_GetRuntime(JSContext *c){return c;}
static inline void JS_MarkValue(JSRuntime *r,JSValueConst v,JS_MarkFunc *m){
    /* Every retained JS field is already a strong Global until released. */
    (void)r;(void)v;(void)m;
}
static JSValue JS_Throw(JSContext *c,JSValue exception){
    JS_FreeValue(c,c->thrown);c->thrown=exception;c->exception_pending=1;return JS_EXCEPTION;
}
static JSValue JS_GetException(JSContext *c){
    JSValue result=c->thrown;c->thrown=JS_UNDEFINED;c->exception_pending=0;return result;
}
static inline void v8_scope(V8Scope *s){
    v8__HandleScope__CONSTRUCT(s->handles,V8ISO);
    v8__TryCatch__CONSTRUCT(s->tc,V8ISO);
}
static inline int v8_done(V8Scope *s){
    int bad=v8__TryCatch__HasCaught(s->tc);
    if(bad)JS_Throw(&vm,keep(v8__TryCatch__Exception(s->tc)));
    v8__TryCatch__DESTRUCT(s->tc);
    v8__HandleScope__DESTRUCT(s->handles);
    return bad;
}
static inline JSValue v8_return(V8Scope *s,V result){
    JSValue out=keep(result);
    if(v8_done(s)){JS_FreeValue(&vm,out);return JS_EXCEPTION;}
    return out;
}
#define V8_SCOPE V8Scope vs;v8_scope(&vs)
#define V8_RETURN(expr) return v8_return(&vs,(expr))
static V v8_str(const char *s,size_t n){
    return n<=INT_MAX?v8__String__NewFromUtf8(V8ISO,s,0,(int)n):NULL;
}
static V v8_key(const char *s){return v8_str(s,strlen(s));}
static JSValue v8_fail(JSContext *c,int type,const char *fmt,...){
    char msg[512];va_list args;
    va_start(args,fmt);vsnprintf(msg,sizeof msg,fmt,args);va_end(args);
    V8_SCOPE;V m=v8_key(msg);
    V e=type==0?v8__Exception__TypeError(m):
        type==1?v8__Exception__RangeError(m):v8__Exception__Error(m);
    return JS_Throw(c,v8_return(&vs,e));
}
#define JS_ThrowTypeError(c,...) v8_fail(c,0,__VA_ARGS__)
#define JS_ThrowRangeError(c,...) v8_fail(c,1,__VA_ARGS__)
#define JS_ThrowInternalError(c,...) v8_fail(c,2,__VA_ARGS__)

static inline void *js_realloc(JSContext *c,void *old,size_t size){
    /* Also subject to process RLIMIT_AS. Fail allocation before uncontrolled growth. */
    void *p=size<=16u*1024*1024?realloc(old,size):NULL;
    if(!p&&size)JS_ThrowRangeError(c,"Native allocation budget exceeded");
    return p;
}
static inline void *js_malloc(JSContext *c,size_t size){return js_realloc(c,NULL,size);}
static inline void *js_mallocz(JSContext *c,size_t size){
    void *v=js_malloc(c,size);if(v)memset(v,0,size);return v;
}
static inline char *js_strdup(JSContext *c,const char *s){
    size_t n=strlen(s)+1;char *p=js_malloc(c,n);if(p)memcpy(p,s,n);return p;
}
static inline void js_free(JSContext *c,void *p){(void)c;free(p);}
#define js_free_rt js_free
static inline int JS_IsObject(JSValueConst x){return V8_OWNED(x)&&v8__Value__IsObject(x);}
static inline int JS_IsBool(JSValueConst x){return x==JS_TRUE||x==JS_FALSE;}
static inline int JS_HasException(JSContext *c){return c->exception_pending;}
static inline int JS_IsString(JSValueConst x){return V8_OWNED(x)&&v8__Value__IsString(x);}
static inline int JS_IsNumber(JSValueConst x){return V8_OWNED(x)&&v8__Value__IsNumber(x);}
static inline int JS_IsArray(JSContext *c,JSValueConst x){
    (void)c;return V8_OWNED(x)&&v8__Value__IsArray(x);
}
static inline int JS_IsSymbol(JSValueConst x){return V8_OWNED(x)&&v8__Value__IsSymbol(x);}
static inline int JS_IsConstructor(JSContext *c,JSValueConst x){(void)c;return JS_IsObject(x)&&v8__Object__IsConstructor(x);}
static inline int JS_IsFunction(JSContext *c,JSValueConst x){(void)c;return JS_IsObject(x)&&v8__Object__IsCallable(x);}
static inline JSValue JS_NewBool(JSContext *c,int x){(void)c;return x?JS_TRUE:JS_FALSE;}
static inline JSValue JS_NewInt32(JSContext *c,int32_t x){(void)c;V8_SCOPE;V8_RETURN(v8__Integer__New(V8ISO,x));}
static inline JSValue JS_NewUint32(JSContext *c,uint32_t x){(void)c;V8_SCOPE;V8_RETURN(v8__Integer__NewFromUnsigned(V8ISO,x));}
static inline JSValue JS_NewFloat64(JSContext *c,double x){(void)c;V8_SCOPE;V8_RETURN(v8__Number__New(V8ISO,x));}
static inline int JS_ToBool(JSContext *c,JSValueConst v){(void)c;return v8__Value__BooleanValue(raw(v),V8ISO);}
static int JS_ToInt32(JSContext *c,int32_t *n,JSValueConst v){
    (void)c;V8_SCOPE;V x=v8__Value__ToInt32(raw(v),V8CTX);
    if(x)*n=(int32_t)v8__Integer__Value(x);
    return v8_done(&vs)||!x?-1:0;
}
static int JS_ToUint32(JSContext *c,uint32_t *n,JSValueConst v){
    (void)c;V8_SCOPE;V x=v8__Value__ToUint32(raw(v),V8CTX);
    if(x)*n=(uint32_t)v8__Integer__Value(x);
    return v8_done(&vs)||!x?-1:0;
}
static int JS_ToFloat64(JSContext *c,double *n,JSValueConst v){
    (void)c;V8_SCOPE;V x=v8__Value__ToNumber(raw(v),V8CTX);
    if(x)*n=v8__Number__Value(x);
    return v8_done(&vs)||!x?-1:0;
}
static int JS_ToIndex(JSContext *c,uint64_t *n,JSValueConst v){
    double d;if(JS_ToFloat64(c,&d,v)<0)return -1;
    if(isnan(d))d=0;
    d=trunc(d);
    if(d<0||d>9007199254740991.0){JS_ThrowRangeError(c,"Invalid index");return -1;}
    *n=(uint64_t)d;return 0;
}
/* Only for slices returned by JS_ToCStringLen2(..., 1). Unlike the normal
 * UTF-8 constructor, a CharacterData slice may contain an unpaired surrogate.
 * Keep the non-scalar code units as UTF-16 until JS consumes the result. */
static JSValue vm_from_units(JSContext *c,const char *s,size_t n){
    const unsigned char *p=(const unsigned char *)s;
    if(n>12u*1024*1024)return JS_ThrowRangeError(c,"Character data too large");
    uint16_t *units=js_malloc(c,(n+1)*sizeof *units);
    if(!units)return JS_EXCEPTION;
    int count=0;
    for(size_t i=0;i<n;){
        unsigned k=p[i++];
        if(k>=0x80u){
            if(k<0xc2u||k>=0xf0u)goto invalid;
            int more=k<0xe0u?1:2;
            k&=more==1?31u:15u;
            if(more==2&&k==0&&i<n&&p[i]<0xa0u)goto invalid;
            while(more--){
                if(i>=n||(p[i]&0xc0u)!=0x80u)goto invalid;
                k=(k<<6)|(p[i++]&63u);
            }
        }
        units[count++]=(uint16_t)k;
    }
    {
        V8_SCOPE;V v=v8__String__NewFromTwoByte(V8ISO,units,0,count);
        free(units);V8_RETURN(v);
    }
invalid:
    free(units);return JS_ThrowTypeError(c,"Invalid character data");
}
static JSValue JS_NewStringLen(JSContext *c,const char *s,size_t n){
    (void)c;V8_SCOPE;V8_RETURN(v8_str(s?s:"",n));
}
static inline JSValue JS_NewString(JSContext *c,const char *s){return JS_NewStringLen(c,s,strlen(s));}
static inline JSValue JS_ToString(JSContext *c,JSValueConst v){
    (void)c;V8_SCOPE;V8_RETURN(v8__Value__ToString(raw(v),V8CTX));
}
static const char *JS_ToCStringLen2(JSContext *c,size_t *len,JSValueConst x,int cesu){
    V8_SCOPE;V s=v8__Value__ToString(raw(x),V8CTX);
    if(!s){v8_done(&vs);return NULL;}
    size_t chars=v8__String__Length(s),n=0;
    if(chars>4u*1024*1024){v8_done(&vs);JS_ThrowRangeError(c,"String budget exceeded");return NULL;}
    char *out=NULL;
    if(cesu){
        uint16_t *p=js_malloc(c,(chars+1)*sizeof(*p));
        if(p){
            v8__String__Write_v2(s,V8ISO,0,(uint32_t)chars,p,0);
            out=js_malloc(c,chars*3+1);
            for(size_t j=0;out&&j<chars;j++){
                unsigned k=p[j];
                if(k<128)out[n++]=(char)k;
                else{
                    if(k>=2048){out[n++]=(char)(224|(k>>12));out[n++]=(char)(128|((k>>6)&63));}
                    else out[n++]=(char)(192|(k>>6));
                    out[n++]=(char)(128|(k&63));
                }
            }
            free(p);
        }
    }else{
        size_t capacity=(size_t)v8__String__Utf8Length(s,V8ISO);
        out=js_malloc(c,capacity+1);
        if(out)n=v8__String__WriteUtf8_v2(s,V8ISO,out,capacity,2,NULL);
    }
    if(v8_done(&vs)){free(out);return NULL;}
    if(out)out[n]='\0';
    if(len)*len=n;
    return out;
}
static inline const char *JS_ToCStringLen(JSContext *c,size_t *n,JSValueConst x){
    return JS_ToCStringLen2(c,n,x,0);
}
static inline const char *JS_ToCString(JSContext *c,JSValueConst x){return JS_ToCStringLen(c,NULL,x);}
static inline void JS_FreeCString(JSContext *c,const char *s){(void)c;free((void *)s);}
static inline JSAtom JS_NewAtom(JSContext *c,const char *key){return JS_NewString(c,key);}
static inline JSAtom JS_NewAtomUInt32(JSContext *c,uint32_t key){
    char s[16];snprintf(s,sizeof s,"%u",key);return JS_NewAtom(c,s);
}
static inline JSAtom JS_ValueToAtom(JSContext *c,JSValueConst x){
    return JS_IsSymbol(x)?JS_DupValue(c,x):JS_ToString(c,x);
}
#define JS_AtomToValue JS_DupValue
#define JS_AtomToCStringLen JS_ToCStringLen
#endif
