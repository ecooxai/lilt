#ifndef LILT_V8_OBJECT_H
#define LILT_V8_OBJECT_H
#include "core.h"
static inline int vm_same_object(JSValue a,JSValue b){
    return JS_IsObject(a)&&JS_IsObject(b)&&v8__Value__StrictEquals(a,b);
}
static JSValue JS_GetGlobalObject(JSContext *c){
    (void)c;V8_SCOPE;V8_RETURN(v8__Context__Global(V8CTX));
}
static JSValue JS_NewObject(JSContext *c){
    (void)c;V8_SCOPE;V8_RETURN(v8__Object__New(V8ISO));
}
static JSValue JS_NewArray(JSContext *c){
    (void)c;V8_SCOPE;V8_RETURN(v8__Array__New(V8ISO,0));
}
static JSValue JS_NewObjectProto(JSContext *c,JSValueConst p){
    if(!JS_IsObject(p)&&!JS_IsNull(p))return JS_NewObject(c);
    V8_SCOPE;V8_RETURN(v8__Object__New__with_prototype_and_properties(V8ISO,raw(p),NULL,NULL,0));
}
static int JS_SetPrototype(JSContext *c,JSValueConst o,JSValueConst proto){
    if(!JS_IsObject(o)||(!JS_IsObject(proto)&&!JS_IsNull(proto))){
        JS_ThrowTypeError(c,"Invalid prototype");return -1;
    }
    V8_SCOPE;int ok=v8__Object__SetPrototype(o,V8CTX,raw(proto));
    return v8_done(&vs)||ok!=1?-1:1;
}
static JSValue JS_GetProperty(JSContext *c,JSValueConst o,JSAtom k){
    if(JS_IsException(k)||JS_IsException(o))return JS_EXCEPTION;
    (void)c;V8_SCOPE;
    V target=JS_IsObject(o)?o:v8__Value__ToObject(raw(o),V8CTX);
    V8_RETURN(target?v8__Object__Get(target,V8CTX,raw(k)):NULL);
}
static JSValue JS_GetPropertyStr(JSContext *c,JSValueConst o,const char *k){
    if(JS_IsException(o))return JS_EXCEPTION;
    (void)c;V8_SCOPE;
    V target=JS_IsObject(o)?o:v8__Value__ToObject(raw(o),V8CTX);
    V8_RETURN(target?v8__Object__Get(target,V8CTX,v8_key(k)):NULL);
}
static JSValue JS_GetPropertyUint32(JSContext *c,JSValueConst o,uint32_t k){
    (void)c;V8_SCOPE;
    V target=JS_IsObject(o)?o:v8__Value__ToObject(raw(o),V8CTX);
    V8_RETURN(target?v8__Object__GetIndex(target,V8CTX,k):NULL);
}
static int JS_HasProperty(JSContext *c,JSValueConst o,JSAtom k){
    if(!JS_IsObject(o)||JS_IsException(k))return -1;
    (void)c;V8_SCOPE;int b=v8__Object__Has(o,V8CTX,raw(k));
    return v8_done(&vs)||b==2?-1:b;
}
static int v8_put(JSContext *c,JSValueConst o,const char *key,uint32_t index,JSValue v){
    if(!JS_IsObject(o)||JS_IsException(v)){JS_FreeValue(c,v);return -1;}
    V8_SCOPE;
    int rc=key?v8__Object__Set(o,V8CTX,v8_key(key),raw(v)):v8__Object__SetIndex(o,V8CTX,index,raw(v));
    JS_FreeValue(c,v);
    return v8_done(&vs)||rc==2?-1:rc;
}
#define JS_SetPropertyStr(c,o,k,v) v8_put(c,o,k,0,v)
#define JS_SetPropertyUint32(c,o,k,v) v8_put(c,o,NULL,k,v)
static int JS_DefinePropertyValue(JSContext *c,JSValueConst o,JSAtom k,JSValue v,int attrs){
    if(!JS_IsObject(o)||!V8_OWNED(k)||JS_IsException(v)){JS_FreeValue(c,v);return -1;}
    int mask=(attrs&JS_PROP_WRITABLE?0:1)|(attrs&JS_PROP_ENUMERABLE?0:2)|(attrs&JS_PROP_CONFIGURABLE?0:4);
    V8_SCOPE;
    int rc=v8__Object__DefineOwnProperty(o,V8CTX,k,raw(v),mask);
    JS_FreeValue(c,v);
    return v8_done(&vs)||rc==2?-1:rc;
}
static int JS_DefinePropertyValueStr(JSContext *c,JSValueConst o,const char *key,JSValue v,int attrs){
    JSAtom k=JS_NewAtom(c,key);int rc=JS_DefinePropertyValue(c,o,k,v,attrs);JS_FreeAtom(c,k);return rc;
}
static int JS_DefinePropertyValueUint32(JSContext *c,JSValueConst o,uint32_t index,JSValue v,int attrs){
    JSAtom k=JS_NewAtomUInt32(c,index);int rc=JS_DefinePropertyValue(c,o,k,v,attrs);JS_FreeAtom(c,k);return rc;
}
static int JS_DefinePropertyGetSet(JSContext *c,JSValueConst o,JSAtom k,JSValue get,JSValue set,int attrs){
    int rc=-1;
    if(JS_IsObject(o)&&V8_OWNED(k)&&!JS_IsException(get)&&!JS_IsException(set)){
        V8_SCOPE;
        uintptr_t desc[2];
        v8__PropertyDescriptor__CONSTRUCT__Get_Set(desc,raw(get),raw(set));
        v8__PropertyDescriptor__set_configurable(desc,!!(attrs&JS_PROP_CONFIGURABLE));
        v8__PropertyDescriptor__set_enumerable(desc,!!(attrs&JS_PROP_ENUMERABLE));
        rc=v8__Object__DefineProperty(o,V8CTX,k,desc);
        v8__PropertyDescriptor__DESTRUCT(desc);
        if(v8_done(&vs)||rc==2)rc=-1;
    }
    JS_FreeValue(c,get);JS_FreeValue(c,set);return rc;
}
static int JS_GetOwnProperty(JSContext *c,JSPropertyDescriptor *d,JSValueConst o,JSAtom k){
    if(!JS_IsObject(o)||!V8_OWNED(k))return -1;
    V8_SCOPE;V v=v8__Object__GetOwnPropertyDescriptor(o,V8CTX,k);
    int present=v&&!v8__Value__IsUndefined(v);
    if(present&&d){
        *d=(JSPropertyDescriptor){0};
        /* The page may have replaced Object.prototype. */
        const char *keys[]={"value","get","set"};
        V *dest[]={&d->value,&d->getter,&d->setter};
        for(unsigned j=0;j<3;j++){
            V name=v8_key(keys[j]);
            if(v8__Object__HasOwnProperty(v,V8CTX,name)==1){
                if(j)d->flags|=JS_PROP_GETSET;
                *dest[j]=keep(v8__Object__Get(v,V8CTX,name));
            }
        }
    }
    (void)c;return v8_done(&vs)||!v?-1:present;
}
static void JS_FreePropertyEnum(JSContext *c,JSPropertyEnum *entries,uint32_t count){
    for(uint32_t j=0;j<count;j++)JS_FreeAtom(c,entries[j].atom);
    free(entries);
}
static int JS_GetOwnPropertyNames(JSContext *c,JSPropertyEnum **out,uint32_t *number,JSValueConst o,int flags){
    if(!JS_IsObject(o))return -1;
    int filter=(flags&JS_GPN_ENUM_ONLY?2:0)|(flags&JS_GPN_STRING_MASK?0:8)|(flags&JS_GPN_SYMBOL_MASK?0:16);
    V8_SCOPE;
    V names=v8__Object__GetOwnPropertyNames(o,V8CTX,filter,0);
    uint32_t n=names?v8__Array__Length(names):0;
    if(!names||n>65536){v8_done(&vs);if(n>65536)JS_ThrowRangeError(c,"Too many property names");return -1;}
    JSPropertyEnum *entries=js_mallocz(c,(n+1)*sizeof *entries);
    if(!entries){v8_done(&vs);return -1;}
    uint32_t j=0;
    for(;j<n;j++){
        V name=v8__Object__GetIndex(names,V8CTX,j);
        if(!name)break;
        if(!v8__Value__IsString(name)&&!v8__Value__IsSymbol(name))name=v8__Value__ToString(name,V8CTX);
        if(!name)break;
        entries[j].atom=keep(name);entries[j].is_enumerable=!!(flags&JS_GPN_ENUM_ONLY);
    }
    if(v8_done(&vs)||j!=n){JS_FreePropertyEnum(c,entries,j);return -1;}
    *out=entries;*number=n;return 0;
}
static int JS_SetConstructor(JSContext *c,JSValueConst ctor,JSValueConst proto){
    if(!JS_IsObject(proto)||!JS_IsFunction(c,ctor))return -1;
    int p=JS_DefinePropertyValueStr(c,ctor,"prototype",JS_DupValue(c,proto),0);
    int f=JS_DefinePropertyValueStr(c,proto,"constructor",JS_DupValue(c,ctor),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    return p<1||f<1?-1:0;
}
/* Native object slots are indexed by a non-observable identity hash and
 * compared for exact identity, never by a public JS property or prototype.
 * Hold them for this bounded, single-document worker's lifetime. */
static V8Native *v8_native(JSValueConst obj){
    if(!JS_IsObject(obj))return NULL;
    unsigned b=(unsigned)v8__Object__GetIdentityHash(obj)%V8_HASH_BUCKETS;
    for(int k=vm.buckets[b];k;k=vm.native[k].next)
        if(v8__Value__StrictEquals(obj,vm.native[k].handle))return &vm.native[k];
    return NULL;
}
static JSClassID JS_NewClassID(JSClassID *id){
    if(!*id)*id=++vm.class_count;
    return *id;
}
static int JS_NewClass(JSRuntime *rt,JSClassID cls,const JSClassDef *def){
    if(!cls||cls>=V8_CLASS_COUNT||rt->classes[cls].class_name)return -1;
    rt->classes[cls]=*def;return 0;
}
static void JS_SetClassProto(JSContext *c,JSClassID cls,JSValue proto){
    if(cls>=V8_CLASS_COUNT){JS_FreeValue(c,proto);return;}
    JS_FreeValue(c,c->prototypes[cls]);c->prototypes[cls]=proto;
}
static JSValue JS_GetClassProto(JSContext *c,JSClassID cls){
    return cls>=V8_CLASS_COUNT?JS_UNDEFINED:JS_DupValue(c,c->prototypes[cls]);
}
static JSClassID JS_GetClassID(JSValueConst x){
    if(!JS_IsObject(x))return 0;
    if(v8__Value__IsArrayBuffer(x))return 1;
    if(v8__Value__IsUint8Array(x))return 2;
    if(v8__Value__IsDataView(x))return 3;
    V8Native *entry=v8_native(x);
    return entry?entry->cls:0;
}
static JSValue JS_NewObjectProtoClass(JSContext *c,JSValueConst proto,JSClassID cls){
    if(cls>=V8_CLASS_COUNT||!vm.classes[cls].class_name||vm.native_count+1>=V8_NATIVE_SLOTS)
        return JS_ThrowRangeError(c,"Native object budget exceeded");
    JSValue obj=JS_NewObjectProto(c,proto);
    if(JS_IsException(obj))return obj;
    unsigned b=(unsigned)v8__Object__GetIdentityHash(obj)%V8_HASH_BUCKETS;
    int slot=++vm.native_count;
    vm.native[slot]=(V8Native){JS_DupValue(c,obj),cls,NULL,vm.buckets[b]};vm.buckets[b]=slot;
    return obj;
}
static JSValue JS_NewObjectClass(JSContext *c,JSClassID cls){
    return cls>=V8_CLASS_COUNT?JS_EXCEPTION:JS_NewObjectProtoClass(c,c->prototypes[cls],cls);
}
static void JS_SetOpaque(JSValue obj,void *data){
    V8Native *entry=v8_native(obj);if(entry)entry->data=data;
}
static void *JS_GetOpaque(JSValueConst obj,JSClassID cls){
    V8Native *entry=v8_native(obj);return entry&&entry->cls==cls?entry->data:NULL;
}
static void *JS_GetOpaque2(JSContext *c,JSValueConst obj,JSClassID cls){
    void *data=JS_GetOpaque(obj,cls);
    if(!data)JS_ThrowTypeError(c,"Incompatible receiver");
    return data;
}
#endif
