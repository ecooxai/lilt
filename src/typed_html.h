#ifndef LILT_TYPED_HTML_H
#define LILT_TYPED_HTML_H
#if !defined(LILT_TYPED_FIXTURE) || !defined(LILT_ISOLATED_ENTRY) || !defined(LILT_ENTRY_FRAME) || \
    defined(LILT_TEST_NETWORK) || defined(LILT_PINNED_SESSION) || defined(LILT_LOCAL_WEBGPU) || defined(LILT_V8)
#error Trusted value conformance is restricted to the sealed synthetic worker
#endif
#include "typed_policy.h"
/* Capsule state for one document. JS never supplies brands, a policy list,
 * or an execution grant. Stored values outlive all JS-visible wrappers. */
extern TTProfile tt_profile;
enum { TT_HTML, TT_SCRIPT, TT_URL, TT_BRANDS };
static const char *const tt_creators[]={"createHTML","createScript","createScriptURL"};
static const char *const tt_predicates[]={"isHTML","isScript","isScriptURL"};
typedef struct {JSValue token,payload;int kind;} TTValue;
typedef struct {JSValue object,callback[TT_BRANDS];char name[TT_NAME];} TTRule;
static TTValue tt_values[TT_VALUES];
static TTRule tt_rule[TT_POLICIES];
static JSValue tt_factory;
static int tt_default=-1,tt_count,tt_rules,tt_depth,tt_installed;

static int tt_find(JSValueConst target){
    for(int i=0;i<tt_count;i++)if(vm_same_object(tt_values[i].token,target))return i;
    return -1;
}
static int tt_property(JSContext *c,JSValueConst obj,const char *name,JSCFunctionMagic *fn,int n,int kind){
    JSValue f=JS_NewCFunctionMagic(c,fn,name,n,JS_CFUNC_generic_magic,kind);
    if(JS_IsException(f))return -1;
    return JS_DefinePropertyValueStr(c,obj,name,f,JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)<0?-1:0;
}
static JSValue tt_string(JSContext *c,JSValueConst self,int n,JSValueConst *args,int op){
    (void)n;(void)args;
    int i=tt_find(self);
    if(i<0||tt_values[i].kind!=op)return JS_ThrowTypeError(c,"Not a trusted value");
    return JS_DupValue(c,tt_values[i].payload);
}
/* This creates a value only. It never evaluates a string or authorizes
 * a URL; dynamic scripts and subresources stay disabled for this realm. */
static JSValue tt_wrap(JSContext *c,JSValueConst text,int kind){
    if(tt_count>=TT_VALUES)return JS_ThrowRangeError(c,"Value limit");
    JSValue obj=JS_NewObject(c);
    if(JS_IsException(obj))return JS_EXCEPTION;
    if(tt_property(c,obj,"toString",tt_string,0,kind)||tt_property(c,obj,"toJSON",tt_string,0,kind)){
        JS_FreeValue(c,obj);return JS_EXCEPTION;
    }
    tt_values[tt_count++]=(TTValue){JS_DupValue(c,obj),JS_DupValue(c,text),kind};
    return obj;
}
static JSValue tt_test(JSContext *c,JSValueConst self,int n,JSValueConst *args,int kind){
    if(!vm_same_object(self,tt_factory)||n<1)return JS_ThrowTypeError(c,"Missing trusted type argument");
    int i=tt_find(args[0]);
    return JS_NewBool(c,i>=0&&tt_values[i].kind==kind);
}
static JSValue tt_call(JSContext *c,int rule,int kind,int n,JSValueConst *args,int implicit){
    JSValueConst fn=tt_rule[rule].callback[kind];
    if(n<1||n>16||!JS_IsFunction(c,fn)||tt_depth>=4)
        return JS_ThrowTypeError(c,"Policy conversion unavailable");
    tt_depth++;
    JSValue input=JS_ToString(c,args[0]),out=JS_EXCEPTION;
    if(!JS_IsException(input)){
        JSValue values[16];values[0]=input;
        for(int j=1;j<n;j++)values[j]=args[j];
        JSValue v=JS_Call(c,fn,JS_UNDEFINED,n,values);
        if(!JS_IsException(v)){
            if(implicit&&(JS_IsNull(v)||JS_IsUndefined(v)))out=JS_ThrowTypeError(c,"Rejected by default policy");
            else out=JS_ToString(c,v);
        }
        JS_FreeValue(c,v);
    }
    JS_FreeValue(c,input);tt_depth--;
    return out;
}
static JSValue tt_convert(JSContext *c,JSValueConst self,int n,JSValueConst *args,int kind){
    int i=0;
    while(i<tt_rules&&!vm_same_object(tt_rule[i].object,self))i++;
    if(i==tt_rules)return JS_ThrowTypeError(c,"Expected a trusted type policy");
    JSValue s=tt_call(c,i,kind,n,args,0);
    if(JS_IsException(s))return JS_EXCEPTION;
    JSValue value=tt_wrap(c,s,kind);JS_FreeValue(c,s);return value;
}
static JSValue tt_create(JSContext *c,JSValueConst self,int n,JSValueConst *args,int op){
    (void)op;
    if(!vm_same_object(self,tt_factory)||n<1)return JS_ThrowTypeError(c,"Missing policy name");
    size_t len=0;
    const char *name=JS_ToCStringLen(c,&len,args[0]);
    if(!name)return JS_EXCEPTION;
    JSValue result=JS_EXCEPTION;
    JSValue callbacks[TT_BRANDS]={JS_UNDEFINED,JS_UNDEFINED,JS_UNDEFINED};
    if(n>1&&!JS_IsNull(args[1])&&!JS_IsUndefined(args[1])){
        if(!JS_IsObject(args[1])){JS_ThrowTypeError(c,"Policy options must be a dictionary");goto end;}
        for(int k=0;k<TT_BRANDS;k++){
            callbacks[k]=JS_GetPropertyStr(c,args[1],tt_creators[k]);
            if(JS_IsException(callbacks[k]))goto end;
            if(!JS_IsUndefined(callbacks[k])&&!JS_IsFunction(c,callbacks[k])){
                JS_ThrowTypeError(c,"Policy callback required");goto end;
            }
        }
    }
    /* Option access may re-enter createPolicy. Check duplicate rules and
     * capacity after all user-provided property reads, before registration. */
    int duplicate=0;
    for(int i=0;i<tt_rules;i++)duplicate|=!strcmp(tt_rule[i].name,name);
    if(tt_rules>=TT_POLICIES||strlen(name)!=len||!tt_admit(&tt_profile,name,duplicate)){
        JS_ThrowTypeError(c,"Policy name not allowed");goto end;
    }
    JSValue obj=JS_NewObject(c);if(JS_IsException(obj))goto end;
    if(JS_DefinePropertyValueStr(c,obj,"name",JS_NewString(c,name),JS_PROP_ENUMERABLE)<0){
        JS_FreeValue(c,obj);goto end;
    }
    for(int k=0;k<TT_BRANDS;k++)if(tt_property(c,obj,tt_creators[k],tt_convert,1,k)){
        JS_FreeValue(c,obj);goto end;
    }
    TTRule *rule=&tt_rule[tt_rules];rule->object=JS_DupValue(c,obj);
    memcpy(rule->name,name,len+1);
    for(int k=0;k<TT_BRANDS;k++)rule->callback[k]=JS_DupValue(c,callbacks[k]);
    if(!strcmp(name,"default"))tt_default=tt_rules;
    tt_rules++;result=obj;
end:
    JS_FreeCString(c,name);
    for(int k=0;k<TT_BRANDS;k++)JS_FreeValue(c,callbacks[k]);
    return result;
}
static JSValue tt_default_policy(JSContext *c,JSValueConst self,int n,JSValueConst *args,int op){
    (void)n;(void)args;(void)op;
    if(!vm_same_object(self,tt_factory))return JS_ThrowTypeError(c,"Expected a trusted type factory");
    return tt_default<0?JS_NULL:JS_DupValue(c,tt_rule[tt_default].object);
}
static int tt_begin(JSContext *c,JSValue global){
    if(!tt_profile.active||tt_installed)return -1;
    tt_factory=JS_NewObject(c);if(JS_IsException(tt_factory))return -1;
    tt_installed=1;
    if(tt_property(c,tt_factory,"createPolicy",tt_create,1,0))return -1;
    for(int k=0;k<TT_BRANDS;k++)if(tt_property(c,tt_factory,tt_predicates[k],tt_test,1,k))return -1;
    JSAtom key=JS_NewAtom(c,"defaultPolicy");
    JSValue getter=JS_NewCFunctionMagic(c,tt_default_policy,"defaultPolicy",0,JS_CFUNC_generic_magic,0);
    int rc=JS_DefinePropertyGetSet(c,tt_factory,key,getter,JS_UNDEFINED,JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,key);if(rc<0)return -1;
    JSValue empty=JS_NewString(c,"");
    for(int k=0;k<2;k++){
        JSValue v=tt_wrap(c,empty,k);
        if(JS_IsException(v)||JS_DefinePropertyValueStr(c,tt_factory,k?"emptyScript":"emptyHTML",v,JS_PROP_ENUMERABLE)<0){
            JS_FreeValue(c,empty);return -1;
        }
    }
    JS_FreeValue(c,empty);
    return JS_DefinePropertyValueStr(c,global,"trustedTypes",JS_DupValue(c,tt_factory),JS_PROP_ENUMERABLE)<0?-1:0;
}
static void tt_end(JSContext *c){
    for(int i=0;i<tt_count;i++){
        JS_FreeValue(c,tt_values[i].token);
        JS_FreeValue(c,tt_values[i].payload);
    }
    for(int i=0;i<tt_rules;i++){
        JS_FreeValue(c,tt_rule[i].object);
        for(int k=0;k<TT_BRANDS;k++)JS_FreeValue(c,tt_rule[i].callback[k]);
    }
    if(tt_installed)JS_FreeValue(c,tt_factory);
    tt_count=tt_rules=tt_depth=tt_installed=0;tt_default=-1;
}
static JSValue tt_markup(JSContext *c,JSValueConst input,const char *sink,int clear){
    int i=tt_find(input);
    if(i>=0&&tt_values[i].kind==TT_HTML)return JS_DupValue(c,tt_values[i].payload);
    if(!tt_profile.required)return clear?JS_NewString(c,""):JS_ToString(c,input);
    if(tt_default<0)return JS_ThrowTypeError(c,"TrustedHTML is required");
    JSValue args[]={clear?JS_NewString(c,""):JS_DupValue(c,input),JS_NewString(c,"TrustedHTML"),JS_NewString(c,sink)};
    JSValue result=tt_call(c,tt_default,TT_HTML,3,args,1);
    for(int j=0;j<3;j++)JS_FreeValue(c,args[j]);
    return result;
}
/* A separate inert-fragment ceiling. Even a valid policy cannot activate
 * a script, event handler, URL, style, media or custom-element callback. */
static int tt_inert(const char *s,size_t len){
    static const char *const tags[]={"<span>","</span>","<b>","</b>","<em>","</em>","<p>","</p>"};
    if(!s||len>4096||memchr(s,0,len))return 0;
    for(size_t i=0;i<len;){
        if(s[i]!='<'){i++;continue;}
        size_t k=0;
        for(;k<sizeof tags/sizeof *tags;k++){
            size_t n=strlen(tags[k]);
            if(n<=len-i&&!memcmp(tags[k],s+i,n)){i+=n;break;}
        }
        if(k==sizeof tags/sizeof *tags)return 0;
    }
    return 1;
}
#endif
