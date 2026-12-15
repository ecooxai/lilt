#ifndef LILT_WEB_MODULE_H
#define LILT_WEB_MODULE_H
/* Source bytes are prepared by the parent, never fetched by QuickJS.
 * A module graph can contain only explicitly authorized module resources.
 * Normalization alone does not grant loading permission. */
static char *module_url(const char *base,const char *spec){
    if(!base||!*base||!spec||!*spec||strpbrk(spec,"\\\r\n\t")||
       (!web(spec)&&!local(spec)&&*spec!='/'&&strncmp(spec,"./",2)&&strncmp(spec,"../",3)))return NULL;
    return resolve_url(base,spec);
}
static char *module_normalize(JSContext *c,const char *base,const char *spec,void *opaque){
    (void)opaque;
    char *url=module_url(base,spec);
    if(!url){JS_ThrowTypeError(c,"Invalid or bare module specifier");return NULL;}
    char *name=js_strdup(c,url);g_free(url);return name;
}
static JSValue module_resolve(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int index){
    (void)self;
    if(!argc||index<0||(unsigned)index>=page.scripts)return JS_ThrowTypeError(c,"Missing module specifier");
    const char *spec=JS_ToCString(c,argv[0]);if(!spec)return JS_EXCEPTION;
    const char *base=program_info[index].url;
    char *url=module_url(*base?base:page.address,spec);JS_FreeCString(c,spec);
    if(!url)return JS_ThrowTypeError(c,"Invalid or bare module specifier");
    JSValue result=JS_NewString(c,url);g_free(url);return result;
}
static JSValue compile_module(JSContext *c,unsigned i,const char *name){
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
    if(page.descriptor[i])return JS_ThrowTypeError(c,"Not a program");
#endif
    JSValue value=JS_Eval(c,source_bytes+page.offsets[i],page.offsets[i+1]-page.offsets[i]-1,
                          name,JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    if(JS_IsException(value))return value;
    JSModuleDef *m=JS_VALUE_GET_PTR(value);
    JSValue meta=JS_GetImportMeta(c,m);
    const char *url=*program_info[i].url?program_info[i].url:page.address;
    int bad=JS_IsException(meta)||
        JS_DefinePropertyValueStr(c,meta,"url",JS_NewString(c,url),JS_PROP_C_W_E)<0||
        JS_DefinePropertyValueStr(c,meta,"resolve",JS_NewCFunctionMagic(c,module_resolve,"resolve",1,
                                        JS_CFUNC_generic_magic,(int)i),JS_PROP_C_W_E)<0;
    JS_FreeValue(c,meta);
    if(bad){JS_FreeValue(c,value);return JS_EXCEPTION;}
    return value;
}
static JSModuleDef *module_load(JSContext *c,const char *url,void *opaque,JSValueConst attributes){
    (void)opaque;(void)attributes;
    for(unsigned i=0;i<page.scripts;i++){
        const ProgramInfo *s=&program_info[i];
        if(s->kind<MODULE_ENTRY||!*s->url||strcmp(s->url,url))continue;
        JSValue value=compile_module(c,i,url);
        if(JS_IsException(value))return NULL;
        JSModuleDef *m=JS_VALUE_GET_PTR(value);
        /* The realm module map owns the compiled definition. */
        JS_FreeValue(c,value);return m;
    }
    JS_ThrowTypeError(c,"Module is not in the approved source list");return NULL;
}
static int module_attributes(JSContext *c,void *unused,JSValueConst attributes){
    (void)unused;
    if(!JS_IsUndefined(attributes)){
        JSPropertyEnum *props=NULL;uint32_t count=0;
        if(JS_GetOwnPropertyNames(c,&props,&count,attributes,JS_GPN_STRING_MASK)<0)return -1;
        JS_FreePropertyEnum(c,props,count);
        if(count){JS_ThrowTypeError(c,"Import attributes are not supported");return -1;}
    }
    return 0;
}
static int program_turn(JSContext *c,JSRuntime *rt,unsigned i){
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
    if(page.descriptor[i])return 1;
#endif
#ifdef LILT_OFFLINE_SURFACE
    if(program_info[i].kind==SCRIPT_STATE)return 1;
#endif
#ifdef LILT_ENTRY_FRAME
    trial_metrics->attempted++;
#ifdef LILT_BUNDLE_FRAME
    trial_current_program=i;
#endif
#endif
    ProgramInfo *s=&program_info[i];JSValue value;
    if(s->kind<MODULE_ENTRY){
        value=JS_Eval(c,source_bytes+page.offsets[i],page.offsets[i+1]-page.offsets[i]-1,
                      *s->url?s->url:page.address,JS_EVAL_TYPE_GLOBAL);
    }else if(*s->url){
        value=JS_LoadModule(c,page.address,s->url);
    }else{
        /* Each inline module has its own lexical environment. The fragment
         * distinguishes entries but isn't exposed as the import.meta URL. */
        g_autofree char *name=g_strdup_printf("%.*s#inline-%u",(int)strcspn(page.address,"#"),page.address,i);
        JSValue compiled=compile_module(c,i,name);if(JS_IsException(compiled))return 1;
        value=JS_EvalFunction(c,compiled);
    }
    if(s->kind<MODULE_ENTRY&&JS_IsException(value)){
#ifdef LILT_OFFLINE_PAIR
        pair_pending(i);
#endif
        int handled=report_pending(c,*s->url?s->url:page.address);
        /* Keep the one-script CLI failure signal; unrelated programs in the
         * same document must still receive their own turn. Module graph and
         * resource policy failures remain fail-closed. */
        unsigned active=0;
        for(unsigned j=0;j<page.scripts;j++)active+=program_info[j].kind<MODULE_PRELOAD;
        if(handled<0||(!handled&&active<2))return 1;
        value=JS_UNDEFINED;
    }
    int error=JS_IsException(value)||jobs(c,rt);
    /* No unbounded waits for top-level await. Settled jobs may fulfill it;
     * pending timers/network cannot block initial document delivery. */
    if(!error&&s->kind>=MODULE_ENTRY&&JS_PromiseState(c,value)!=JS_PROMISE_FULFILLED)error=1;
    JS_FreeValue(c,value);return error;
}
/* The classic script is current through cleanup, including the outermost
 * microtask checkpoint. Restore the previous entry before the element load
 * event and its own listener jobs. Modules never set currentScript. */
static int program_eval(JSContext *c,JSRuntime *rt,unsigned i){
    int saved=dynamic_current;
    const ProgramInfo *p=program_info+i;
    int node=script_node[i];
    dynamic_current=p->kind<MODULE_ENTRY?node:-1;
#ifdef LILT_OFFLINE_PAIR
    pair_begin(i,p->kind);
#endif
    int status=program_turn(c,rt,i);
#ifdef LILT_OFFLINE_PAIR
    pair_end(i,status);
#endif
    dynamic_current=saved;
    if(status)return status;
    if((p->bits&PS_SRC)&&*p->url&&node>=0)
        return resource_script_event(c,rt,(unsigned)node,1);
    return 0;
}
static int ready_change(JSContext *c,JSRuntime *rt,JSValue doc,const char *state){
    setstr(c,doc,"readyState",state);
    JSValue ev=new_event(c,"readystatechange",0,0,0,0);
    if(JS_IsException(ev))return 1;
    JSValue value=dispatch(c,doc,ev);
    int error=JS_IsException(value)||jobs(c,rt);
    JS_FreeValue(c,value);JS_FreeValue(c,ev);return error;
}
static int run_programs(JSContext *c,JSRuntime *rt,JSValue global,JSValue doc){
    JS_SetModuleLoaderFunc2(rt,module_normalize,module_load,module_attributes,NULL);
    for(unsigned i=0;i<page.scripts;i++){
        if(script_reveal(c,global,i))return 1;
        if(program_info[i].kind==CLASSIC_SYNC&&program_eval(c,rt,i))return 1;
    }
    stamp(NT_INTERACTIVE);
    if(ready_change(c,rt,doc,"interactive"))return 1;
    /* All authorized resources are already available. Use reproducible
     * document order for the ready async queue, then ordered defer/modules. */
    for(int async=1;async>=0;--async)for(unsigned i=0;i<page.scripts;i++){
        int kind=program_info[i].kind;
        if(kind==CLASSIC_SYNC||kind>=MODULE_PRELOAD)continue;
        if((kind==CLASSIC_ASYNC||kind==MODULE_ASYNC)!=async)continue;
        if(program_eval(c,rt,i))return 1;
    }
    stamp(NT_CONTENT_START);
    if(emit_event(c,rt,global,doc,1))return 1;
    stamp(NT_CONTENT_END);
#ifdef LILT_TEST_NETWORK
    if(broker_drain(c,rt,0,0))return 1;
#endif
    stamp(NT_COMPLETE);
    if(ready_change(c,rt,doc,"complete"))return 1;
    stamp(NT_LOAD_START);
    if(emit_event(c,rt,global,doc,2))return 1;
    stamp(NT_LOAD_END);
    return 0;
}
#endif
