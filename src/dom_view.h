#ifndef LILT_DOM_VIEW_H
#define LILT_DOM_VIEW_H
/* A page owns its query objects. read-only geometry always comes from the
 * host; listeners are notified only at an accepted viewport transition. */
enum { VIEW_QUERIES=64 };
typedef struct {
    JSValue object,change;
    char media[MEDIA_QUERY_BYTES+1];
    int matches;
} ViewQuery;
static ViewQuery view_queries[VIEW_QUERIES];
static unsigned view_count;
static JSValue mql_proto,mql_event_proto;
static JSValue viewport_read(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)argc;(void)argv;
    return mode==2?JS_NewFloat64(c,page.viewport.scale/1000.0):
        JS_NewInt32(c,(int)(mode?page.viewport.height:page.viewport.width));
}
static ViewQuery *mql_owner(JSValueConst object){
    for(unsigned i=0;i<view_count;i++)
        if(vm_same_object(view_queries[i].object,object))return &view_queries[i];
    return NULL;
}
static JSValue mql_get(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    ViewQuery *q=mql_owner(self);if(!q)return JS_ThrowTypeError(c,"Expected a MediaQueryList");
    if(mode==0)return JS_NewString(c,q->media);
    if(mode==1)return JS_NewBool(c,q->matches);
    if(mode==2)return JS_DupValue(c,q->change);
    JSValue fn=argc&&JS_IsFunction(c,argv[0])?JS_DupValue(c,argv[0]):JS_NULL;
    JS_FreeValue(c,q->change);q->change=fn;return JS_UNDEFINED;
}
static JSValue mql_listener(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int remove){
    if(!mql_owner(self)||!argc)return JS_ThrowTypeError(c,"Expected a query list and listener");
    JSValue args[2]={JS_NewString(c,"change"),argv[0]};
    JSValue answer=on_event(c,self,2,args,remove);
    JS_FreeValue(c,args[0]);return answer;
}
static JSValue mql_create(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)mode;
    if(!argc)return JS_ThrowTypeError(c,"Expected a media query");
    size_t n=0;
    const char *text=JS_ToCStringLen(c,&n,argv[0]);
    if(!text)return JS_EXCEPTION;
    if(view_count>=VIEW_QUERIES||n>MEDIA_QUERY_BYTES){
        JS_FreeCString(c,text);return JS_ThrowRangeError(c,"Media query limit");
    }
    ViewQuery *q=&view_queries[view_count];
    q->object=JS_NewObjectProto(c,mql_proto);q->change=JS_NULL;
    if(JS_IsException(q->object)){JS_FreeCString(c,text);return JS_EXCEPTION;}
    if(memchr(text,0,n)||!mq_normalize(text,q->media))strcpy(q->media,"not all");
    JS_FreeCString(c,text);
    q->matches=mq_evaluate(page.viewport,q->media);view_count++;
    return JS_DupValue(c,q->object);
}
static int mql_init_event(JSContext *c,JSValue event,JSValue media,int matches){
    if(JS_SetPrototype(c,event,mql_event_proto)<0){JS_FreeValue(c,media);return -1;}
    int flags=JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE;
    if(JS_DefinePropertyValueStr(c,event,"media",media,flags)<0||
       JS_DefinePropertyValueStr(c,event,"matches",JS_NewBool(c,matches),flags)<0)return -1;
    return 0;
}
static JSValue mql_new_event(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)mode;
    JSValue event=event_ctor(c,self,argc,argv,0);
    if(JS_IsException(event))return JS_EXCEPTION;
    JSValueConst options=argc>1?argv[1]:JS_UNDEFINED;
    int matches=bool_property(c,options,"matches");
    if(matches<0){JS_FreeValue(c,event);return JS_EXCEPTION;}
    JSValue init=JS_IsObject(options)?JS_GetPropertyStr(c,options,"media"):JS_UNDEFINED;
    if(JS_IsException(init)){JS_FreeValue(c,event);return JS_EXCEPTION;}
    JSValue media=JS_IsUndefined(init)?JS_NewString(c,""):JS_ToString(c,init);
    JS_FreeValue(c,init);
    if(JS_IsException(media)||mql_init_event(c,event,media,matches)){
        JS_FreeValue(c,event);return JS_EXCEPTION;
    }
    return event;
}
static int mql_notify(JSContext *c,ViewQuery *q){
    JSValue ev=new_event(c,q?"change":"resize",0,0,0,0);
    if(JS_IsException(ev))return -1;
    EventState *state=event_state(ev);if(state)state->trusted=1;
    if(q&&mql_init_event(c,ev,JS_NewString(c,q->media),q->matches)){
        JS_FreeValue(c,ev);return -1;
    }
    JSValue result=dispatch(c,q?q->object:ev_global,ev);
    JS_FreeValue(c,ev);
    int bad=JS_IsException(result);JS_FreeValue(c,result);
    return bad?-1:0;
}
static int viewport_update(JSContext *c,MediaViewport next){
    if(!viewport_valid(next)||viewport_same(page.viewport,next))return -1;
    int resized=page.viewport.width!=next.width||page.viewport.height!=next.height;
    page.viewport=next;
    unsigned count=view_count;
    int changed[VIEW_QUERIES];
    for(unsigned i=0;i<count;i++){
        ViewQuery *q=&view_queries[i];int matches=mq_evaluate(next,q->media);
        changed[i]=q->matches!=matches;q->matches=matches;
    }
    if(resized&&mql_notify(c,NULL))return -1;
    for(unsigned i=0;i<count;i++)
        if(changed[i]&&mql_notify(c,&view_queries[i]))return -1;
    return 0;
}
static int viewport_listening(JSContext *c){
    for(int i=0;i<observer_count;i++){
        Observer *l=&observers[i];if(l->removed)continue;
        if((!strcmp(l->name,"resize")&&vm_same_object(l->target,ev_global))||
           (!strcmp(l->name,"change")&&mql_owner(l->target)))return 1;
    }
    for(unsigned i=0;i<view_count;i++)if(!JS_IsNull(view_queries[i].change))return 1;
    JSAtom key=JS_NewAtom(c,"onresize");
    int yes=JS_HasProperty(c,ev_global,key);JS_FreeAtom(c,key);return yes;
}
static int viewport_begin(JSContext *c,JSValue global){
    JSValue symbol=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,symbol,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,symbol);
    int bad=ce_interface(c,global,key,"MediaQueryList",&mql_proto,proto_target,0);
    if(!bad){
        mql_event_proto=JS_NewObjectProto(c,proto_event[0]);
        JSValue ctor=JS_NewCFunctionMagic(c,mql_new_event,"MediaQueryListEvent",1,JS_CFUNC_constructor_magic,0);
        if(JS_IsException(mql_event_proto)||JS_IsException(ctor)||
           JS_DefinePropertyValue(c,mql_event_proto,key,JS_NewString(c,"MediaQueryListEvent"),JS_PROP_CONFIGURABLE)<0||
           JS_SetConstructor(c,ctor,mql_event_proto)<0){
            JS_FreeValue(c,ctor);bad=1;
        }else bad=JS_SetPropertyStr(c,global,"MediaQueryListEvent",ctor)<0;
    }
    JS_FreeAtom(c,key);if(bad)return -1;
    if(shadow_property(c,mql_proto,"media",mql_get,0,-1)||
       shadow_property(c,mql_proto,"matches",mql_get,1,-1)||
       shadow_property(c,mql_proto,"onchange",mql_get,2,3)||
       shadow_property(c,global,"innerWidth",viewport_read,0,-1)||
       shadow_property(c,global,"innerHeight",viewport_read,1,-1)||
       shadow_property(c,global,"devicePixelRatio",viewport_read,2,-1))return -1;
    method(c,mql_proto,"addListener",mql_listener,1,0);
    method(c,mql_proto,"removeListener",mql_listener,1,1);
    method(c,global,"matchMedia",mql_create,1,0);
    return 0;
}
static void viewport_end(JSContext *c){
    for(unsigned i=0;i<view_count;i++){
        JS_FreeValue(c,view_queries[i].object);JS_FreeValue(c,view_queries[i].change);
    }
    JS_FreeValue(c,mql_proto);JS_FreeValue(c,mql_event_proto);
}
#endif
