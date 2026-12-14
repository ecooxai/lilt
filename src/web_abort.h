#ifndef LILT_WEB_ABORT_H
#define LILT_WEB_ABORT_H
/* Cancellation belongs to the one-document realm. A request owns a dependent
 * signal, not the mutable controller; propagation marks every dependent
 * before the first callback can inspect state. All links are marked for GC. */
enum { WEB_DEPENDENTS=128 };
typedef struct {
    JSValue parent,reason,*children;
    unsigned count;
    int aborted;
} WebSignal;
typedef struct {JSValue signal;} WebController;
static JSClassID signal_class,controller_class;
static void web_signal_free(JSRuntime *rt,JSValue obj){
    WebSignal *s=JS_GetOpaque(obj,signal_class);if(!s)return;
    JS_FreeValueRT(rt,s->parent);JS_FreeValueRT(rt,s->reason);
    for(unsigned i=0;i<s->count;i++)JS_FreeValueRT(rt,s->children[i]);
    js_free_rt(rt,s->children);js_free_rt(rt,s);
}
static void web_signal_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark){
    WebSignal *s=JS_GetOpaque(obj,signal_class);if(!s)return;
    JS_MarkValue(rt,s->parent,mark);JS_MarkValue(rt,s->reason,mark);
    for(unsigned i=0;i<s->count;i++)JS_MarkValue(rt,s->children[i],mark);
}
static void web_controller_free(JSRuntime *rt,JSValue obj){
    WebController *s=JS_GetOpaque(obj,controller_class);if(s){JS_FreeValueRT(rt,s->signal);js_free_rt(rt,s);}
}
static void web_controller_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark){
    WebController *s=JS_GetOpaque(obj,controller_class);if(s)JS_MarkValue(rt,s->signal,mark);
}
static JSValue signal_make(JSContext *c,JSValueConst source){
    JSValue obj=JS_NewObjectClass(c,signal_class);if(JS_IsException(obj))return obj;
    WebSignal *s=js_mallocz(c,sizeof *s);
    if(!s){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,s);s->reason=s->parent=JS_UNDEFINED;
    if(JS_IsUndefined(source)||JS_IsNull(source))return obj;
    WebSignal *root=JS_GetOpaque2(c,source,signal_class);if(!root)goto fail;
    if(root->aborted){
        s->reason=JS_DupValue(c,root->reason);s->aborted=1;return obj;
    }
    JSValue from=JS_IsUndefined(root->parent)?source:root->parent;
    root=JS_GetOpaque(from,signal_class);
    if(root->count>=WEB_DEPENDENTS){JS_ThrowRangeError(c,"Too many signal followers");goto fail;}
    JSValue *a=js_realloc(c,root->children,(root->count+1)*sizeof *a);
    if(!a)goto fail;
    root->children=a;a[root->count++]=JS_DupValue(c,obj);
    s->parent=JS_DupValue(c,from);return obj;
fail:
    JS_FreeValue(c,obj);return JS_EXCEPTION;
}
static JSValue signal_abort(JSContext *c,JSValue self,JSValueConst reason){
    WebSignal *root=JS_GetOpaque(self,signal_class);
    if(root->aborted)return JS_UNDEFINED;
    root->reason=JS_IsUndefined(reason)?
        exception_value(c,"AbortError","The operation was aborted"):JS_DupValue(c,reason);
    if(JS_IsException(root->reason))return JS_EXCEPTION;
    root->aborted=1;
    for(unsigned i=0;i<root->count;i++){
        WebSignal *s=JS_GetOpaque(root->children[i],signal_class);
        s->reason=JS_DupValue(c,root->reason);s->aborted=1;
        JS_FreeValue(c,s->parent);s->parent=JS_UNDEFINED;
    }
    for(unsigned i=0;i<=root->count;i++){
        JSValue event=new_event(c,"abort",0,0,0,0);
        if(JS_IsException(event))return JS_EXCEPTION;
        JSValue ret=dispatch(c,i?root->children[i-1]:self,event);
        JS_FreeValue(c,event);
        if(JS_IsException(ret))return JS_EXCEPTION;
        JS_FreeValue(c,ret);
    }
    for(unsigned i=0;i<root->count;i++)JS_FreeValue(c,root->children[i]);
    root->count=0;js_free(c,root->children);root->children=NULL;
    return JS_UNDEFINED;
}
static JSValue signal_op(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;
    WebSignal *s=JS_GetOpaque2(c,self,signal_class);if(!s)return JS_EXCEPTION;
    if(!key)return JS_NewBool(c,s->aborted);
    if(key==1)return JS_DupValue(c,s->reason);
    return s->aborted?JS_Throw(c,JS_DupValue(c,s->reason)):JS_UNDEFINED;
}
static JSValue controller_op(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    WebController *p=JS_GetOpaque2(c,self,controller_class);if(!p)return JS_EXCEPTION;
    return key?signal_abort(c,p->signal,argc?argv[0]:JS_UNDEFINED):JS_DupValue(c,p->signal);
}
static JSValue abort_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int key){
    if(!key)return JS_ThrowTypeError(c,"Illegal constructor");
    if(key==2){
        JSValue obj=signal_make(c,JS_UNDEFINED);
        if(JS_IsException(obj))return obj;
        if(JS_IsException(signal_abort(c,obj,argc?argv[0]:JS_UNDEFINED))){JS_FreeValue(c,obj);return JS_EXCEPTION;}
        return obj;
    }
    JSValue proto=JS_GetPropertyStr(c,target,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue obj=JS_NewObjectProtoClass(c,proto,controller_class);JS_FreeValue(c,proto);
    if(JS_IsException(obj))return obj;
    WebController *s=js_mallocz(c,sizeof *s);
    if(!s){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,s);s->signal=signal_make(c,JS_UNDEFINED);
    if(JS_IsException(s->signal)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    return obj;
}
static int aborts_begin(JSContext *c,JSValueConst global){
    const JSClassDef defs[]={
        {.class_name="AbortSignal",.finalizer=web_signal_free,.gc_mark=web_signal_mark},
        {.class_name="AbortController",.finalizer=web_controller_free,.gc_mark=web_controller_mark}};
    for(int i=0;i<2;i++){
        JSClassID *cls=i?&controller_class:&signal_class;JS_NewClassID(cls);
        if(JS_NewClass(JS_GetRuntime(c),*cls,&defs[i]))return -1;
        JSValue p=i?JS_NewObject(c):JS_NewObjectProto(c,proto_target);
        JS_SetClassProto(c,*cls,JS_DupValue(c,p));
        JSValue ctor=JS_NewCFunctionMagic(c,abort_new,defs[i].class_name,0,JS_CFUNC_constructor_magic,i);
        if(JS_SetConstructor(c,ctor,p)<0){JS_FreeValue(c,ctor);JS_FreeValue(c,p);return -1;}
        web_label(c,global,p,defs[i].class_name);
        if(i){
            media_getset(c,p,"signal",controller_op,0,0);method(c,p,"abort",controller_op,0,1);
        }else{
            media_getset(c,p,"aborted",signal_op,0,0);media_getset(c,p,"reason",signal_op,1,0);
            method(c,p,"throwIfAborted",signal_op,0,2);method(c,ctor,"abort",abort_new,0,2);
            JS_SetPropertyStr(c,p,"onabort",JS_NULL);
        }
        JS_FreeValue(c,p);if(JS_SetPropertyStr(c,global,defs[i].class_name,ctor)<0)return -1;
    }
    return 0;
}
#endif
