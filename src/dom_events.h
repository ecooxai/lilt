#ifndef LILT_DOM_EVENTS_H
#define LILT_DOM_EVENTS_H
/* C DOM event service in the one-document, one-frame interpreter process.
 * No threads, timers, file access, navigation or dispatch to native widgets.
 * Event propagation model: https://dom.spec.whatwg.org/#dispatching-events
 * The per-frame object pool is released at the end of this document. */
enum { EV_LIMIT=256, LISTENER_LIMIT=256, PATH_LIMIT=NODES+2, EVENT_NAME=128 };
typedef struct {JSValue name,message;int code;} DOMFailure;
static JSClassID failure_class;
static JSValue exception_proto;
static void exception_free(JSRuntime *rt,JSValue obj){
    DOMFailure *d=JS_GetOpaque(obj,failure_class);if(!d)return;
    JS_FreeValueRT(rt,d->name);JS_FreeValueRT(rt,d->message);js_free_rt(rt,d);
}
static JSValue exception_get(JSContext *c,JSValueConst obj,int argc,JSValueConst *args,int key){
    (void)argc;(void)args;
    DOMFailure *d=JS_GetOpaque2(c,obj,failure_class);if(!d)return JS_EXCEPTION;
    return key==2?JS_NewInt32(c,d->code):JS_DupValue(c,key?d->message:d->name);
}
static JSValue exception_value(JSContext *c,const char *name,const char *message){
    static const char *names[]={"","IndexSizeError","DOMStringSizeError","HierarchyRequestError",
         "WrongDocumentError","InvalidCharacterError","NoDataAllowedError","NoModificationAllowedError",
         "NotFoundError","NotSupportedError","InUseAttributeError","InvalidStateError","SyntaxError",
         "InvalidModificationError","NamespaceError","InvalidAccessError","ValidationError","TypeMismatchError",
         "SecurityError","NetworkError","AbortError","URLMismatchError","QuotaExceededError","TimeoutError",
         "InvalidNodeTypeError","DataCloneError"};
    int code=0;for(int i=1;i<26;i++)if(!strcmp(name,names[i]))code=i;
    JSValue obj=JS_NewObjectProtoClass(c,exception_proto,failure_class);
    if(JS_IsException(obj))return obj;
    DOMFailure *d=js_mallocz(c,sizeof *d);
    if(!d){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,d);d->code=code;d->name=JS_NewString(c,name);d->message=JS_NewString(c,message);
    if(JS_IsException(d->name)||JS_IsException(d->message)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    return obj;
}
static JSValue throw_dom(JSContext *c,const char *name,const char *message){
    return JS_Throw(c,exception_value(c,name,message));
}
static JSValue exception_ctor(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int kind){
    (void)self;(void)kind;
    const char *message=argc?JS_ToCString(c,argv[0]):"";
    if(!message)return JS_EXCEPTION;
    const char *name=argc>1?JS_ToCString(c,argv[1]):"Error";
    JSValue obj=name?exception_value(c,name,message):JS_EXCEPTION;
    if(argc)JS_FreeCString(c,message);
    if(argc>1&&name)JS_FreeCString(c,name);
    return obj;
}
static int exceptions_start(JSContext *c,JSValue global){
    JS_NewClassID(&failure_class);
    const JSClassDef def={.class_name="DOMException",.finalizer=exception_free};
    if(JS_NewClass(JS_GetRuntime(c),failure_class,&def))return -1;
    JSValue error=JS_GetPropertyStr(c,global,"Error"),proto=JS_GetPropertyStr(c,error,"prototype");
    exception_proto=JS_NewObjectProto(c,proto);JS_FreeValue(c,proto);JS_FreeValue(c,error);
    JSValue ctor=JS_NewCFunctionMagic(c,exception_ctor,"DOMException",0,JS_CFUNC_constructor_magic,0);
    if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,exception_proto)<0){JS_FreeValue(c,ctor);return -1;}
    const char *names[]={"INDEX_SIZE_ERR","DOMSTRING_SIZE_ERR","HIERARCHY_REQUEST_ERR","WRONG_DOCUMENT_ERR",
        "INVALID_CHARACTER_ERR","NO_DATA_ALLOWED_ERR","NO_MODIFICATION_ALLOWED_ERR","NOT_FOUND_ERR",
        "NOT_SUPPORTED_ERR","INUSE_ATTRIBUTE_ERR","INVALID_STATE_ERR","SYNTAX_ERR","INVALID_MODIFICATION_ERR",
        "NAMESPACE_ERR","INVALID_ACCESS_ERR","VALIDATION_ERR","TYPE_MISMATCH_ERR","SECURITY_ERR","NETWORK_ERR",
        "ABORT_ERR","URL_MISMATCH_ERR","QUOTA_EXCEEDED_ERR","TIMEOUT_ERR","INVALID_NODE_TYPE_ERR","DATA_CLONE_ERR"};
    for(int i=0;i<25;i++){
        JS_DefinePropertyValueStr(c,ctor,names[i],JS_NewInt32(c,i+1),JS_PROP_ENUMERABLE);
        JS_DefinePropertyValueStr(c,exception_proto,names[i],JS_NewInt32(c,i+1),JS_PROP_ENUMERABLE);
    }
    const char *properties[]={"name","message","code"};
    for(int i=0;i<3;i++){
        JSAtom k=JS_NewAtom(c,properties[i]);
        JS_DefinePropertyGetSet(c,exception_proto,k,
            JS_NewCFunctionMagic(c,exception_get,"get",0,JS_CFUNC_generic_magic,i),
            JS_UNDEFINED,JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
        JS_FreeAtom(c,k);
    }
    return JS_SetPropertyStr(c,global,"DOMException",ctor);
}
typedef struct {int retarget,closed;} EventPathStep;
typedef struct {
    JSValue object,target,current,detail;int initialized,trusted,error_event;
    JSValue *path;
    EventPathStep *steps;int step;
    int count,phase,halt,immediate,active,passive,prevented,bubbles,cancelable,composed;
    double timestamp;
    char name[EVENT_NAME];
} EventState;
typedef struct {
    JSValue target,fn,signal;
    int capture,passive,once,removed;
    char name[EVENT_NAME];
} Observer;
static EventState event_pool[EV_LIMIT];
static Observer observers[LISTENER_LIMIT];
static JSValue proto_event[4],proto_target,ev_doc,ev_global;
static int event_count,observer_count,dispatch_depth;
static unsigned char activating[NODES];

static int identical(JSValueConst a,JSValueConst b){
    return JS_IsObject(a)&&JS_IsObject(b)&&JS_VALUE_GET_PTR(a)==JS_VALUE_GET_PTR(b);
}
static EventState *event_state(JSValueConst self){
    for(int i=0;i<event_count;i++)if(identical(self,event_pool[i].object))return &event_pool[i];
    return NULL;
}
static int bool_property(JSContext *c,JSValueConst obj,const char *name){
    if(!JS_IsObject(obj))return 0;
    JSValue x=JS_GetPropertyStr(c,obj,name);
    if(JS_IsException(x))return -1;
    int yes=JS_ToBool(c,x);JS_FreeValue(c,x);return yes;
}
static JSValue ev_get(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int key){
    (void)argc;(void)args;
    EventState *e=event_state(self);
    if(!e)return JS_ThrowTypeError(c,"Not an Event");
    switch(key){
    case 0:return JS_NewString(c,e->name);
    case 1:return JS_DupValue(c,e->steps?e->path[e->steps[e->step].retarget]:e->target);
    case 2:return JS_DupValue(c,e->current);
    case 3:return JS_NewInt32(c,e->phase);
    case 4:return JS_NewBool(c,e->bubbles);
    case 5:return JS_NewBool(c,e->cancelable);
    case 6:return JS_NewBool(c,e->prevented);
    case 7:return JS_NewBool(c,e->composed);
    case 8:return JS_NewBool(c,e->halt);
    case 9:return JS_NewBool(c,!e->prevented);
    case 10:return JS_NewFloat64(c,e->timestamp);
    case 11:return JS_DupValue(c,e->steps?e->path[e->steps[e->step].retarget]:e->target);
    case 12:return JS_DupValue(c,e->detail);
    case 13:return JS_NewBool(c,e->trusted);
    default:return JS_UNDEFINED;
    }
}
static JSValue ev_set(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int key){
    EventState *e=event_state(self);
    if(!e)return JS_ThrowTypeError(c,"Not an Event");
    if(argc&&key==8&&JS_ToBool(c,args[0]))e->halt=1;
    if(argc&&key==9&&!JS_ToBool(c,args[0])&&e->cancelable&&!e->passive)e->prevented=1;
    return JS_UNDEFINED;
}
static int event_type(JSContext *c,JSValueConst value,char *name){
    size_t length=0;
    const char *s=JS_ToCStringLen(c,&length,value);
    if(!s)return -1;
    if(length>=EVENT_NAME||memchr(s,0,length)){
        JS_FreeCString(c,s);JS_ThrowRangeError(c,"Unsupported event type length");return -1;
    }
    memcpy(name,s,length+1);JS_FreeCString(c,s);return 0;
}
static JSValue ev_op(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int key){
    EventState *e=event_state(self);
    if(!e)return JS_ThrowTypeError(c,"Not an Event");
    if(key==0&&e->cancelable&&!e->passive)e->prevented=1;
    if(key==1||key==2)e->halt=1;
    if(key==2)e->immediate=1;
    if(key==3){
        JSValue path=JS_NewArray(c);
        unsigned n=0;
        for(int i=0;i<e->count;i++){
            if(e->steps&&e->steps[i].closed>=0){
                int at=e->steps[e->step].closed;
                while(at>=0&&at!=e->steps[i].closed)at=e->steps[at+1].closed;
                if(at<0)continue;
            }
            JS_SetPropertyUint32(c,path,n++,JS_DupValue(c,e->path[i]));
        }
        return path;
    }
    if((key==4||key==5)&&!e->active){
        if(!argc)return JS_ThrowTypeError(c,"Missing event name");
        if(event_type(c,args[0],e->name)<0)return JS_EXCEPTION;
        e->bubbles=argc>1&&JS_ToBool(c,args[1]);
        e->cancelable=argc>2&&JS_ToBool(c,args[2]);
        e->initialized=1;e->trusted=e->prevented=e->halt=e->immediate=0;
        if(key==5){JS_FreeValue(c,e->detail);e->detail=argc>3?JS_DupValue(c,args[3]):JS_NULL;}
        JS_FreeValue(c,e->target);e->target=JS_NULL;
    }
    return JS_UNDEFINED;
}
static JSValue new_event(JSContext *c,const char *name,int kind,int bubbles,int cancelable,int composed){
    if(event_count>=EV_LIMIT)return JS_ThrowRangeError(c,"Per-document event limit");
    JSValue obj=JS_NewObjectProto(c,proto_event[kind]);
    if(JS_IsException(obj))return JS_EXCEPTION;
    EventState *e=&event_pool[event_count++];
    e->initialized=1;e->error_event=kind==3;e->object=JS_DupValue(c,obj);e->target=e->current=e->detail=JS_NULL;
    struct timespec now;clock_gettime(CLOCK_MONOTONIC,&now);
    e->timestamp=(now.tv_sec-start.tv_sec)*1000+(now.tv_nsec-start.tv_nsec)/1e6;
    e->bubbles=bubbles;e->cancelable=cancelable;e->composed=composed;
    memcpy(e->name,name,strlen(name)+1);
    JSAtom trusted=JS_NewAtom(c,"isTrusted");
    JS_DefinePropertyGetSet(c,obj,trusted,JS_NewCFunctionMagic(c,ev_get,"isTrusted",0,JS_CFUNC_generic_magic,13),
                            JS_UNDEFINED,JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,trusted);
    return obj;
}
static JSValue event_ctor(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int kind){
    (void)self;
    if(kind==3)return JS_NewObjectProto(c,proto_target);
    if(!argc)return JS_ThrowTypeError(c,"Missing event name");
    char name[EVENT_NAME];
    if(event_type(c,argv[0],name)<0)return JS_EXCEPTION;
    JSValueConst opts=argc>1?argv[1]:JS_UNDEFINED;
    if(!JS_IsUndefined(opts)&&!JS_IsNull(opts)&&!JS_IsObject(opts))return JS_ThrowTypeError(c,"Invalid event dictionary");
    int bubbles=bool_property(c,opts,"bubbles");if(bubbles<0)return JS_EXCEPTION;
    int cancel=bool_property(c,opts,"cancelable");if(cancel<0)return JS_EXCEPTION;
    int composed=bool_property(c,opts,"composed");if(composed<0)return JS_EXCEPTION;
    JSValue obj=new_event(c,name,kind==4?3:kind,bubbles,cancel,composed);
    if(JS_IsException(obj))return JS_EXCEPTION;
    if(kind==1){
        JSValue detail=JS_IsObject(opts)?JS_GetPropertyStr(c,opts,"detail"):JS_NULL;
        if(JS_IsException(detail)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
        event_state(obj)->detail=JS_IsUndefined(detail)?JS_NULL:detail;
    }
    if(kind==4){
        const char *fields[]={"colno","error","filename","lineno","message"};
        for(unsigned i=0;i<5;i++){
            JSValue v=JS_IsObject(opts)?JS_GetPropertyStr(c,opts,fields[i]):JS_UNDEFINED;
            if(JS_IsException(v)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
            JSValue value=JS_NULL;uint32_t n=0;
            if(i==1)value=JS_IsUndefined(v)?JS_NULL:JS_DupValue(c,v);
            else if(i==2||i==4)value=JS_IsUndefined(v)?JS_NewString(c,""):JS_ToString(c,v);
            else if(JS_ToUint32(c,&n,v)<0)value=JS_EXCEPTION;
            else value=JS_NewUint32(c,n);
            JS_FreeValue(c,v);
            if(JS_IsException(value)||JS_DefinePropertyValueStr(c,obj,fields[i],value,JS_PROP_ENUMERABLE)<0){
                JS_FreeValue(c,obj);return JS_EXCEPTION;
            }
        }
    }
    if(kind==2){
        static const char *keys[]={"button","buttons","clientX","clientY","screenX","screenY","detail"};
        for(unsigned i=0;i<sizeof keys/sizeof *keys;i++){
            JSValue v=JS_IsObject(opts)?JS_GetPropertyStr(c,opts,keys[i]):JS_UNDEFINED;
            int32_t n=0;
            if(JS_IsException(v)||JS_ToInt32(c,&n,v)<0){JS_FreeValue(c,v);JS_FreeValue(c,obj);return JS_EXCEPTION;}
            JS_FreeValue(c,v);JS_DefinePropertyValueStr(c,obj,keys[i],JS_NewInt32(c,n),JS_PROP_ENUMERABLE);
        }
    }
    return obj;
}
static int observer_signal_state(JSContext *c,JSValueConst signal);
static JSValue on_event(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int remove){
    if(argc<2)return JS_ThrowTypeError(c,"Missing event name or listener");
    int empty=JS_IsNull(argv[1])||JS_IsUndefined(argv[1]);
    if(!empty&&!JS_IsObject(argv[1]))return JS_ThrowTypeError(c,"Expected a listener");
    char name[EVENT_NAME];if(event_type(c,argv[0],name)<0)return JS_EXCEPTION;
    JSValueConst target=JS_IsObject(self)?self:ev_global;
    JSValueConst opts=argc>2?argv[2]:JS_UNDEFINED;
    int capture=JS_IsObject(opts)?bool_property(c,opts,"capture"):JS_ToBool(c,opts);
    if(capture<0)return JS_EXCEPTION;
    int once=remove?0:bool_property(c,opts,"once");if(once<0)return JS_EXCEPTION;
    int passive=remove?0:bool_property(c,opts,"passive");if(passive<0)return JS_EXCEPTION;
    JSValue signal=JS_UNDEFINED;
    if(!remove&&JS_IsObject(opts)){
        signal=JS_GetPropertyStr(c,opts,"signal");
        if(JS_IsException(signal))return JS_EXCEPTION;
        if(!JS_IsUndefined(signal)){
            int done=observer_signal_state(c,signal);
            if(done){JS_FreeValue(c,signal);return done<0?JS_EXCEPTION:JS_UNDEFINED;}
        }
    }
    if(empty){JS_FreeValue(c,signal);return JS_UNDEFINED;}
    for(int i=0;i<observer_count;i++){
        Observer *l=&observers[i];
        if(!l->removed&&l->capture==capture&&!strcmp(l->name,name)&&
           identical(l->target,target)&&identical(l->fn,argv[1])){
            if(remove)l->removed=1;
            JS_FreeValue(c,signal);return JS_UNDEFINED;
        }
    }
    if(remove)return JS_UNDEFINED;
    if(observer_count>=LISTENER_LIMIT){JS_FreeValue(c,signal);return JS_ThrowRangeError(c,"Per-document listener limit");}
    Observer *l=&observers[observer_count++];l->signal=signal;
    memcpy(l->name,name,strlen(name)+1);l->once=once;l->passive=passive;l->capture=capture;
    l->target=JS_DupValue(c,target);l->fn=JS_DupValue(c,argv[1]);
    return JS_UNDEFINED;
}
static int report_pending(JSContext *c,const char *file);
static int call_event(JSContext *c,EventState *e,JSValue target,int capture,int phase){
    int count=observer_count;
    e->current=target;e->phase=phase;
    for(int i=0;i<count&&!e->immediate;i++){
        Observer *l=&observers[i];
        if(l->removed||l->capture!=capture||!identical(l->target,target)||strcmp(l->name,e->name))continue;
        if(l->once)l->removed=1;
        int direct=JS_IsFunction(c,l->fn);
        JSValue fn=direct?JS_DupValue(c,l->fn):JS_GetPropertyStr(c,l->fn,"handleEvent");
        if(JS_IsException(fn))return -1;
        e->passive=l->passive;
        JSValue ret=JS_Call(c,fn,direct?target:l->fn,1,&e->object);
        e->passive=0;JS_FreeValue(c,fn);
        if(JS_IsException(ret)){
            if(report_pending(c,page.address)<0)return -1;
        }else JS_FreeValue(c,ret);
    }
    if(!capture&&!e->immediate){
        char key[EVENT_NAME+3];
        snprintf(key,sizeof key,"on%s",e->name);
        JSValue fn=JS_GetPropertyStr(c,target,key);
        if(JS_IsException(fn))return -1;
        if(JS_IsFunction(c,fn)){
            int legacy=identical(target,ev_global)&&!strcmp(e->name,"error")&&e->error_event;
            JSValue ret;
            if(legacy){
                JSValue args[5];const char *fields[]={"message","filename","lineno","colno","error"};
                for(unsigned i=0;i<5;i++)args[i]=JS_GetPropertyStr(c,e->object,fields[i]);
                ret=JS_Call(c,fn,target,5,args);
                for(unsigned i=0;i<5;i++)JS_FreeValue(c,args[i]);
            }else ret=JS_Call(c,fn,target,1,&e->object);
            if(JS_IsException(ret)){
                if(report_pending(c,page.address)<0){JS_FreeValue(c,fn);return -1;}
            }else{
                if(JS_IsBool(ret)&&JS_ToBool(c,ret)==legacy&&e->cancelable)e->prevented=1;
                JS_FreeValue(c,ret);
            }
        }
        JS_FreeValue(c,fn);
    }
    return 0;
}
static JSValue dispatch(JSContext *c,JSValueConst target,JSValue event){
    EventState *e=event_state(event);
    if(!e)return JS_ThrowTypeError(c,"Expected Event");
    if(!e->initialized||e->active)return throw_dom(c,"InvalidStateError","Event is uninitialized or dispatching");
    if(dispatch_depth>=12)return JS_ThrowRangeError(c,"Nested event limit");
    dispatch_depth++;e->active=1;
    JSValue path[PATH_LIMIT];
    EventPathStep steps[PATH_LIMIT];
    e->steps=steps;steps[0]=(EventPathStep){0,-1};e->step=0;
    JS_FreeValue(c,e->target);e->target=JS_DupValue(c,target);
    path[0]=e->target;e->path=path;e->count=1;
    int id=node_id(target);
    if(id>=0){
        int origin=shadow_tree_root(id),retarget=0;
        unsigned p=(unsigned)id;
        /* Freeze both path and retargeting before callbacks can move nodes. */
        while(p<page.count&&e->count<NODES){
            if(shadow_is_root((int)p)){
                if(shadow_states[p].closed){
                    for(int j=0;j<e->count;j++)if(steps[j].closed<0&&shadow_contains((int)p,node_id(path[j])))
                        steps[j].closed=e->count-1;
                }
                if(!e->composed&&(int)p==origin)break;
                if(shadow_tree_root(node_id(path[retarget]))==(int)p)retarget=e->count;
                p=shadow_parent(p);
            }else p=slot_for[p]?slot_for[p]-1:page.nodes[p].parent;
            if(p>=page.count)break;
            steps[e->count]=(EventPathStep){retarget,-1};path[e->count++]=elements[p];
        }
        if(p==ORIGINAL_ROOT){
            steps[e->count]=(EventPathStep){retarget,-1};path[e->count++]=ev_doc;
            if(strcmp(e->name,"load")){steps[e->count]=(EventPathStep){retarget,-1};path[e->count++]=ev_global;}
        }
    }else if(identical(target,ev_doc)){
        steps[e->count]=(EventPathStep){0,-1};path[e->count++]=ev_global;
    }
    /* A non-composed event can end at a closed root. Its missing host step
     * is an internal sentinel, never a target exposed to script. */
    if(e->count<PATH_LIMIT)steps[e->count]=(EventPathStep){0,-1};
    int last=steps[e->count-1].retarget;
    int clear=shadow_is_root(shadow_tree_root(node_id(path[last])));
    int status=0;
    for(int i=e->count-1;i>0&&!status&&!e->halt;i--){
        e->step=i;status=call_event(c,e,path[i],1,steps[i].retarget==i?2:1);
    }
    if(!e->halt&&!status){
        e->step=0;status=call_event(c,e,path[0],1,2);
        if(!e->immediate&&!status)status=call_event(c,e,path[0],0,2);
    }
    for(int i=1;i<e->count&&!status&&!e->halt;i++)if(e->bubbles||steps[i].retarget==i){
        e->step=i;status=call_event(c,e,path[i],0,steps[i].retarget==i?2:3);
    }
    if(last||clear){
        JSValue final=clear?JS_NULL:JS_DupValue(c,path[last]);
        JS_FreeValue(c,e->target);e->target=final;
    }
    e->steps=NULL;
    e->path=NULL;e->current=JS_NULL;e->count=e->active=e->phase=e->halt=e->immediate=e->passive=0;
    dispatch_depth--;
    return status<0?JS_EXCEPTION:JS_NewBool(c,!e->prevented);
}
#include "dom_error.h"
static JSValue dispatch_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int click){
    if(click){
        int id=node_id(self);if(id<0)return JS_ThrowTypeError(c,"Expected element");
        if(activating[id])return JS_UNDEFINED;
        activating[id]=1;
        JSValue event=new_event(c,"click",2,1,1,1);
        JSValue ret=JS_IsException(event)?JS_EXCEPTION:dispatch(c,self,event);
        activating[id]=0;JS_FreeValue(c,event);
        if(JS_IsException(ret))return JS_EXCEPTION;
        JS_FreeValue(c,ret);return JS_UNDEFINED;
    }
    if(!argc)return JS_ThrowTypeError(c,"Missing Event");
    EventState *e=event_state(argv[0]);
    if(e&&!e->active)e->trusted=0;
    return dispatch(c,JS_IsObject(self)?self:ev_global,argv[0]);
}
static JSValue task_callback(JSContext *c,int argc,JSValueConst *argv){
    (void)argc;return JS_Call(c,argv[0],JS_UNDEFINED,0,NULL);
}
static JSValue queue_task(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)mode;
    if(!argc||!JS_IsFunction(c,argv[0]))return JS_ThrowTypeError(c,"Expected a callback");
    return JS_EnqueueJob(c,task_callback,1,argv)<0?JS_EXCEPTION:JS_UNDEFINED;
}
static void event_methods(JSContext *c,JSValue object){
    method(c,object,"addEventListener",on_event,2,0);
    method(c,object,"removeEventListener",on_event,2,1);
    method(c,object,"dispatchEvent",dispatch_js,1,0);
}
static JSValue create_event(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)self;(void)mode;
    if(!argc)return JS_ThrowTypeError(c,"Missing event interface");
    const char *s=JS_ToCString(c,args[0]);if(!s)return JS_EXCEPTION;
    int kind=!strcasecmp(s,"event")||!strcasecmp(s,"events")||!strcasecmp(s,"htmlevents")?0:
             !strcasecmp(s,"customevent")?1:
             !strcasecmp(s,"mouseevent")||!strcasecmp(s,"mouseevents")?2:-1;
    JS_FreeCString(c,s);
    if(kind<0)return throw_dom(c,"NotSupportedError","Unsupported event interface");
    JSValue obj=new_event(c,"",kind,0,0,0);
    if(!JS_IsException(obj))event_state(obj)->initialized=0;
    return obj;
}
static int events_start(JSContext *c,JSValue global,JSValue doc){
    if(exceptions_start(c,global)<0)return -1;
    ev_global=global;ev_doc=doc;
    proto_event[0]=JS_NewObject(c);proto_event[1]=JS_NewObjectProto(c,proto_event[0]);
    proto_event[2]=JS_NewObjectProto(c,proto_event[0]);proto_target=JS_NewObject(c);
    proto_event[3]=JS_NewObjectProto(c,proto_event[0]);
    const char *constructors[]={"Event","CustomEvent","MouseEvent","EventTarget","ErrorEvent"};
    const char *constants[]={"NONE","CAPTURING_PHASE","AT_TARGET","BUBBLING_PHASE"};
    for(int i=0;i<5;i++){
        JSValue proto=i==3?proto_target:proto_event[i==4?3:i];
        JSValue cls=JS_NewCFunctionMagic(c,event_ctor,constructors[i],i==3?0:1,JS_CFUNC_constructor_magic,i);
        if(JS_IsException(cls)||JS_SetConstructor(c,cls,proto)<0){JS_FreeValue(c,cls);return -1;}
        if(i<3)for(int j=0;j<4;j++){
            JS_DefinePropertyValueStr(c,cls,constants[j],JS_NewInt32(c,j),JS_PROP_ENUMERABLE);
            if(!i)JS_DefinePropertyValueStr(c,proto,constants[j],JS_NewInt32(c,j),JS_PROP_ENUMERABLE);
        }
        JS_SetPropertyStr(c,global,constructors[i],cls);
    }
    const char *props[]={"type","target","currentTarget","eventPhase","bubbles","cancelable","defaultPrevented",
                         "composed","cancelBubble","returnValue","timeStamp","srcElement"};
    for(int i=0;i<12;i++){
        JSAtom key=JS_NewAtom(c,props[i]);
        JS_DefinePropertyGetSet(c,proto_event[0],key,JS_NewCFunctionMagic(c,ev_get,props[i],0,JS_CFUNC_generic_magic,i),
            i==8||i==9?JS_NewCFunctionMagic(c,ev_set,props[i],1,JS_CFUNC_generic_magic,i):JS_UNDEFINED,
            JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,key);
    }
    const char *methods[]={"preventDefault","stopPropagation","stopImmediatePropagation","composedPath","initEvent"};
    for(int i=0;i<5;i++)method(c,proto_event[0],methods[i],ev_op,i==4?1:0,i);
    JSAtom detail=JS_NewAtom(c,"detail");
    JS_DefinePropertyGetSet(c,proto_event[1],detail,
        JS_NewCFunctionMagic(c,ev_get,"detail",0,JS_CFUNC_generic_magic,12),
        JS_UNDEFINED,JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,detail);
    method(c,proto_event[1],"initCustomEvent",ev_op,1,5);
    method(c,doc,"createEvent",create_event,1,0);
    event_methods(c,proto_target);event_methods(c,global);
    JS_SetPrototype(c,doc,proto_target);
    method(c,global,"queueMicrotask",queue_task,1,0);
    method(c,global,"reportError",report_error,1,0);
    return 0;
}
static void events_finish(JSContext *c){
    for(int i=0;i<observer_count;i++){JS_FreeValue(c,observers[i].target);JS_FreeValue(c,observers[i].fn);JS_FreeValue(c,observers[i].signal);}
    for(int i=0;i<event_count;i++){JS_FreeValue(c,event_pool[i].object);JS_FreeValue(c,event_pool[i].target);JS_FreeValue(c,event_pool[i].detail);}
    JS_FreeValue(c,exception_proto);
    for(int i=0;i<4;i++)JS_FreeValue(c,proto_event[i]);
    JS_FreeValue(c,proto_target);
}
#endif
