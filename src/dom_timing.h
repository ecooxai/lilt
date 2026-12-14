#ifndef LILT_DOM_TIMING_H
#define LILT_DOM_TIMING_H
/* Navigation Timing (https://www.w3.org/TR/navigation-timing/) and time origin.
 * Dates and marks are in milliseconds. One realm owns one document. The
 * offline runner only observes its own delivery/lifecycle, not the separate
 * caller's HTTP transport, so unobserved DNS, TLS and HTTP events stay zero. */
enum {
    NT_START, NT_UNLOAD_START, NT_UNLOAD_END, NT_REDIRECT_START, NT_REDIRECT_END,
    NT_FETCH, NT_DNS_START, NT_DNS_END, NT_CONNECT_START, NT_CONNECT_END,
    NT_TLS, NT_REQUEST, NT_RESPONSE_START, NT_RESPONSE_END, NT_LOADING,
    NT_INTERACTIVE, NT_CONTENT_START, NT_CONTENT_END, NT_COMPLETE,
    NT_LOAD_START, NT_LOAD_END, NT_COUNT
};
static const char *const nt_names[]={
    "navigationStart","unloadEventStart","unloadEventEnd","redirectStart","redirectEnd",
    "fetchStart","domainLookupStart","domainLookupEnd","connectStart","connectEnd",
    "secureConnectionStart","requestStart","responseStart","responseEnd","domLoading",
    "domInteractive","domContentLoadedEventStart","domContentLoadedEventEnd","domComplete",
    "loadEventStart","loadEventEnd"
};
_Static_assert(NT_COUNT==G_N_ELEMENTS(nt_names),"navigation timing slots");
static int64_t lifecycle_time[NT_COUNT];
static JSValue perf_object,legacy_clock,nav_event;
static int clock_active;
static int64_t clock_delta(void){
    int64_t t=now_ticks();
    return t>clock_origin?t-clock_origin:0;
}
static void stamp(unsigned event){
    if(clock_active&&event<NT_COUNT&&!lifecycle_time[event])
        lifecycle_time[event]=lifecycle_time[NT_START]+clock_delta();
}
static JSValue timing_read(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    int modern=mode>=NT_COUNT;
    if(!identical(self,modern?nav_event:legacy_clock))return JS_ThrowTypeError(c,"Invalid timing receiver");
    int64_t t=lifecycle_time[mode%NT_COUNT];
    return JS_NewFloat64(c,(double)(modern&&t?t-lifecycle_time[NT_START]:t));
}
static int timing_kv(JSContext *c,JSValue obj,const char *name,JSValue value){
    return JS_DefinePropertyValueStr(c,obj,name,value,JS_PROP_ENUMERABLE)<0;
}
static JSValue timing_json(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    if(!identical(self,mode==2?perf_object:mode?nav_event:legacy_clock))
        return JS_ThrowTypeError(c,"Invalid performance receiver");
    JSValue obj=JS_NewObject(c);
    if(JS_IsException(obj))return obj;
    if(mode==2){
        if(timing_kv(c,obj,"timeOrigin",JS_NewFloat64(c,(double)lifecycle_time[NT_START])))goto error;
        return obj;
    }
    if(mode){
        if(timing_kv(c,obj,"name",JS_NewString(c,page.address))||
           timing_kv(c,obj,"entryType",JS_NewString(c,"navigation"))||
           timing_kv(c,obj,"initiatorType",JS_NewString(c,"navigation"))||
           timing_kv(c,obj,"startTime",JS_NewInt32(c,0))||
           timing_kv(c,obj,"duration",timing_read(c,self,0,NULL,NT_COUNT+NT_LOAD_END)))goto error;
    }
    for(int i=0;i<NT_COUNT;i++){
        if(mode&&(i==NT_START||i==NT_LOADING))continue;
        if(timing_kv(c,obj,nt_names[i],timing_read(c,self,0,NULL,i+mode*NT_COUNT)))goto error;
    }
    return obj;
error:
    JS_FreeValue(c,obj);return JS_EXCEPTION;
}
static JSValue entry_list(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    if(!identical(self,perf_object))return JS_ThrowTypeError(c,"Invalid Performance receiver");
    if(mode&&!argc)return JS_ThrowTypeError(c,"Entry filter required");
    const char *name=NULL,*type=NULL;
    if(mode==1){
        type=JS_ToCString(c,argv[0]);
        if(!type)return JS_EXCEPTION;
    }else if(mode==2){
        name=JS_ToCString(c,argv[0]);
        if(!name)return JS_EXCEPTION;
        if(argc>1&&!JS_IsUndefined(argv[1])){
            type=JS_ToCString(c,argv[1]);
            if(!type){JS_FreeCString(c,name);return JS_EXCEPTION;}
        }
    }
    JSValue list=JS_NewArray(c);
    if(!JS_IsException(list)&&(!name||!strcmp(name,page.address))&&(!type||!strcmp(type,"navigation"))&&
       JS_SetPropertyUint32(c,list,0,JS_DupValue(c,nav_event))<0){
        JS_FreeValue(c,list);list=JS_EXCEPTION;
    }
    if(name)JS_FreeCString(c,name);
    if(type)JS_FreeCString(c,type);
    return list;
}
static JSValue timing_illegal(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)argc;(void)argv;(void)mode;
    return JS_ThrowTypeError(c,"Illegal constructor");
}
static JSValue timing_type(JSContext *c,JSValueConst global,const char *name,JSValueConst parent){
    JSValue p=JS_IsNull(parent)?JS_NewObject(c):JS_NewObjectProto(c,parent);
    if(JS_IsException(p))return p;
    web_label(c,global,p,name);
    JSValue ctor=JS_NewCFunctionMagic(c,timing_illegal,name,0,JS_CFUNC_constructor_magic,0);
    if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,p)<0){
        JS_FreeValue(c,ctor);JS_FreeValue(c,p);return JS_EXCEPTION;
    }
    if(JS_SetPropertyStr(c,global,name,ctor)<0){JS_FreeValue(c,p);return JS_EXCEPTION;}
    return p;
}
static int timing_getter(JSContext *c,JSValueConst object,const char *key,int slot){
    JSAtom atom=JS_NewAtom(c,key);
    if(atom==JS_ATOM_NULL)return -1;
    JSValue get=JS_NewCFunctionMagic(c,timing_read,key,0,JS_CFUNC_generic_magic,slot);
    int ok=!JS_IsException(get)&&JS_DefinePropertyGetSet(c,object,atom,get,JS_UNDEFINED,
                  JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE)>=0;
    JS_FreeAtom(c,atom);return ok?0:-1;
}
static void timing_end(JSContext *c){
    JS_FreeValue(c,legacy_clock);JS_FreeValue(c,nav_event);JS_FreeValue(c,perf_object);
    clock_active=0;
}
static int timing_init(JSContext *c,JSValueConst global){
    struct timespec epoch;
    if(clock_gettime(CLOCK_REALTIME,&epoch))return -1;
    lifecycle_time[NT_START]=(int64_t)epoch.tv_sec*1000+epoch.tv_nsec/1000000-clock_delta();
    clock_active=1;
    stamp(NT_LOADING);
    JSValue proto=timing_type(c,global,"Performance",proto_target);
    JSValue legacy=timing_type(c,global,"PerformanceTiming",JS_NULL);
    JSValue entry=timing_type(c,global,"PerformanceEntry",JS_NULL);
    JSValue nav=JS_EXCEPTION;
    int ok=0;
    if(JS_IsException(proto)||JS_IsException(legacy)||JS_IsException(entry))goto done;
    nav=timing_type(c,global,"PerformanceNavigationTiming",entry);
    if(JS_IsException(nav))goto done;
    perf_object=JS_NewObjectProto(c,proto);
    legacy_clock=JS_NewObjectProto(c,legacy);
    nav_event=JS_NewObjectProto(c,nav);
    if(JS_IsException(perf_object)||JS_IsException(legacy_clock)||JS_IsException(nav_event))goto done;
    for(int i=0;i<NT_COUNT;i++){
        if(timing_getter(c,legacy,nt_names[i],i))goto done;
        if(i==NT_START||i==NT_LOADING)continue;
        if(timing_getter(c,nav,nt_names[i],i+NT_COUNT))goto done;
    }
    if(timing_getter(c,nav,"duration",NT_COUNT+NT_LOAD_END)||
       timing_kv(c,nav_event,"name",JS_NewString(c,page.address))||
       timing_kv(c,nav_event,"entryType",JS_NewString(c,"navigation"))||
       timing_kv(c,nav_event,"initiatorType",JS_NewString(c,"navigation"))||
       timing_kv(c,nav_event,"startTime",JS_NewInt32(c,0))||
       timing_kv(c,perf_object,"timeOrigin",JS_NewFloat64(c,(double)lifecycle_time[NT_START]))||
       timing_kv(c,perf_object,"timing",JS_DupValue(c,legacy_clock)))goto done;
    method(c,legacy,"toJSON",timing_json,0,0);
    method(c,nav,"toJSON",timing_json,0,1);
    method(c,proto,"toJSON",timing_json,0,2);
    method(c,proto,"now",now_js,0,0);
    method(c,proto,"getEntries",entry_list,0,0);
    method(c,proto,"getEntriesByType",entry_list,1,1);
    method(c,proto,"getEntriesByName",entry_list,1,2);
    ok=JS_SetPropertyStr(c,global,"performance",JS_DupValue(c,perf_object))>=0;
done:
    JS_FreeValue(c,nav);JS_FreeValue(c,entry);JS_FreeValue(c,legacy);JS_FreeValue(c,proto);
    return ok?0:-1;
}
#endif
