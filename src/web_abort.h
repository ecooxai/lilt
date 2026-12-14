#ifndef LILT_WEB_ABORT_H
#define LILT_WEB_ABORT_H
/* Cancellation belongs to the one-document realm. A request owns a dependent
 * signal, not the mutable controller; propagation marks every dependent
 * before the first callback can inspect state. All links are marked for GC. */
enum { WEB_DEPENDENTS=128 };
typedef struct {
    JSValue reason,*children,*roots;
    unsigned count,root_count;
    int aborted,dependent;
} WebSignal;
typedef struct {JSValue signal;} WebController;
static JSClassID signal_class,controller_class;
static void web_signal_free(JSRuntime *rt,JSValue obj){
    WebSignal *s=JS_GetOpaque(obj,signal_class);if(!s)return;
    JS_FreeValueRT(rt,s->reason);
    for(unsigned i=0;i<s->root_count;i++)JS_FreeValueRT(rt,s->roots[i]);
    js_free_rt(rt,s->roots);
    for(unsigned i=0;i<s->count;i++)JS_FreeValueRT(rt,s->children[i]);
    js_free_rt(rt,s->children);js_free_rt(rt,s);
}
static void web_signal_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark){
    WebSignal *s=JS_GetOpaque(obj,signal_class);if(!s)return;
    JS_MarkValue(rt,s->reason,mark);
    for(unsigned i=0;i<s->root_count;i++)JS_MarkValue(rt,s->roots[i],mark);
    for(unsigned i=0;i<s->count;i++)JS_MarkValue(rt,s->children[i],mark);
}
static void web_controller_free(JSRuntime *rt,JSValue obj){
    WebController *s=JS_GetOpaque(obj,controller_class);if(s){JS_FreeValueRT(rt,s->signal);js_free_rt(rt,s);}
}
static void web_controller_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark){
    WebController *s=JS_GetOpaque(obj,controller_class);if(s)JS_MarkValue(rt,s->signal,mark);
}
static int observer_signal_state(JSContext *c,JSValueConst signal){
    WebSignal *s=JS_GetOpaque2(c,signal,signal_class);
    return s?s->aborted:-1;
}
/* Flatten nested dependent sets in creation order. This lets us publish all
 * affected states before invoking any callback, including nested aborts. */
static JSValue signal_compose(JSContext *c,JSValueConst *input,unsigned count,int dependent){
    JSValue obj=JS_NewObjectClass(c,signal_class);if(JS_IsException(obj))return obj;
    WebSignal *s=js_mallocz(c,sizeof *s);
    if(!s){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,s);s->reason=JS_UNDEFINED;s->dependent=dependent;
    JSValue roots[WEB_DEPENDENTS];unsigned used=0;
    for(unsigned i=0;i<count;i++){
        WebSignal *src=JS_GetOpaque2(c,input[i],signal_class);if(!src)goto fail;
        if(src->aborted){
            s->reason=JS_DupValue(c,src->reason);s->aborted=1;return obj;
        }
        unsigned n=src->dependent?src->root_count:1;
        for(unsigned j=0;j<n;j++){
            JSValue from=src->dependent?src->roots[j]:input[i];
            unsigned h=0;while(h<used&&!identical(roots[h],from))h++;
            if(h<used)continue;
            if(used==WEB_DEPENDENTS){JS_ThrowRangeError(c,"Too many signal sources");goto fail;}
            roots[used++]=from;
        }
    }
    if(!used)return obj;
    s->roots=js_malloc(c,used*sizeof(JSValue));if(!s->roots)goto fail;
    /* Grow all affected queues before mutating any graph edge. */
    for(unsigned i=0;i<used;i++){
        WebSignal *root=JS_GetOpaque(roots[i],signal_class);
        if(root->count>=WEB_DEPENDENTS){JS_ThrowRangeError(c,"Too many signal followers");goto fail;}
        JSValue *next=js_realloc(c,root->children,(root->count+1)*sizeof *next);if(!next)goto fail;
        root->children=next;
    }
    for(unsigned i=0;i<used;i++){
        WebSignal *root=JS_GetOpaque(roots[i],signal_class);
        root->children[root->count++]=JS_DupValue(c,obj);
        s->roots[s->root_count++]=JS_DupValue(c,roots[i]);
    }
    return obj;
fail:
    JS_FreeValue(c,obj);return JS_EXCEPTION;
}
static JSValue signal_make(JSContext *c,JSValueConst source){
    if(JS_IsUndefined(source)||JS_IsNull(source))return signal_compose(c,NULL,0,0);
    if(!JS_GetOpaque2(c,source,signal_class))return JS_EXCEPTION;
    return signal_compose(c,&source,1,1);
}
static void detach_sources(JSContext *c,WebSignal *s,JSValueConst self,JSValueConst triggering){
    for(unsigned i=0;i<s->root_count;i++){
        JSValue from=s->roots[i];
        if(!identical(from,triggering)){
            WebSignal *r=JS_GetOpaque(from,signal_class);
            for(unsigned j=0;j<r->count;j++){
                if(!identical(self,r->children[j]))continue;
                JS_FreeValue(c,r->children[j]);r->count--;
                memmove(r->children+j,r->children+j+1,(r->count-j)*sizeof(JSValue));
                break;
            }
        }
        JS_FreeValue(c,from);
    }
    s->root_count=0;js_free(c,s->roots);s->roots=NULL;
}
static JSValue signal_abort(JSContext *c,JSValue self,JSValueConst reason){
    WebSignal *root=JS_GetOpaque(self,signal_class);
    if(root->aborted)return JS_UNDEFINED;
    root->reason=JS_IsUndefined(reason)?
        exception_value(c,"AbortError","The operation was aborted"):JS_DupValue(c,reason);
    if(JS_IsException(root->reason))return JS_EXCEPTION;
    root->aborted=1;
    JSValue *kids=root->children;unsigned n=root->count;
    root->children=NULL;root->count=0;
    for(unsigned i=0;i<n;i++){
        WebSignal *s=JS_GetOpaque(kids[i],signal_class);
        s->reason=JS_DupValue(c,root->reason);s->aborted=1;
        detach_sources(c,s,kids[i],self);
    }
    /* Listeners bound to any affected signal are removed before abort events. */
    for(int i=0;i<observer_count;i++){
        Observer *l=&observers[i];
        WebSignal *s=JS_GetOpaque(l->signal,signal_class);
        if(s&&s->aborted)l->removed=1;
    }
    int failed=0;
    for(unsigned i=0;i<=n;i++){
        JSValue event=new_event(c,"abort",0,0,0,0);
        if(JS_IsException(event)){failed=1;break;}
        event_state(event)->trusted=1; /* Browser notification, never user activation. */
        JSValue ret=dispatch(c,i?kids[i-1]:self,event);
        JS_FreeValue(c,event);
        if(JS_IsException(ret)){failed=1;break;}
        JS_FreeValue(c,ret);
    }
    for(unsigned i=0;i<n;i++)JS_FreeValue(c,kids[i]);
    js_free(c,kids);
    return failed?JS_EXCEPTION:JS_UNDEFINED;
}
/* Read Web IDL sequences once, honoring custom iterables. An invalid entry
 * closes the iterator and fails even when an earlier source was aborted. */
static JSValue signal_any(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)self;(void)key;
    if(!argc||!JS_IsObject(argv[0]))return JS_ThrowTypeError(c,"Expected a signal sequence");
    JSValue iter=JS_GetProperty(c,argv[0],params_it);
    if(JS_IsException(iter))return JS_EXCEPTION;
    JSValue obj=JS_Call(c,iter,argv[0],0,NULL);JS_FreeValue(c,iter);
    if(JS_IsException(obj))return obj;
    if(!JS_IsObject(obj)){JS_FreeValue(c,obj);return JS_ThrowTypeError(c,"Expected an iterator");}
    JSValue step=JS_GetPropertyStr(c,obj,"next"),out=JS_EXCEPTION;
    JSValue input[WEB_DEPENDENTS];unsigned count=0;
    if(JS_IsException(step))goto done;
    for(;;){
        JSValue item=JS_Call(c,step,obj,0,NULL);
        if(JS_IsException(item))break;
        if(!JS_IsObject(item)){JS_FreeValue(c,item);JS_ThrowTypeError(c,"Expected an iterator result");break;}
        int stop=bool_property(c,item,"done");
        if(stop){
            JS_FreeValue(c,item);
            if(stop>0)out=signal_compose(c,input,count,1);
            break;
        }
        JSValue value=JS_GetPropertyStr(c,item,"value");JS_FreeValue(c,item);
        if(JS_IsException(value))break;
        if(count==WEB_DEPENDENTS||!JS_GetOpaque(value,signal_class)){
            JS_FreeValue(c,value);
            JSValue close=JS_GetPropertyStr(c,obj,"return");
            if(JS_IsFunction(c,close))JS_FreeValue(c,JS_Call(c,close,obj,0,NULL));
            JS_FreeValue(c,close);
            if(count==WEB_DEPENDENTS)JS_ThrowRangeError(c,"Too many input signals");
            else JS_ThrowTypeError(c,"Expected an AbortSignal");
            break;
        }
        input[count++]=value;
    }
done:
    for(unsigned i=0;i<count;i++)JS_FreeValue(c,input[i]);
    JS_FreeValue(c,step);JS_FreeValue(c,obj);return out;
}
static JSValue signal_timeout(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key);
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
            method(c,ctor,"any",signal_any,1,0);method(c,ctor,"timeout",signal_timeout,1,0);
            JS_SetPropertyStr(c,p,"onabort",JS_NULL);
        }
        JS_FreeValue(c,p);if(JS_SetPropertyStr(c,global,defs[i].class_name,ctor)<0)return -1;
    }
    return 0;
}
#endif
