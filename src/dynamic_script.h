#ifndef LILT_DYNAMIC_SCRIPT_H
#define LILT_DYNAMIC_SCRIPT_H
#ifndef LILT_TEST_NETWORK
#error "Dynamic source loading is confined to the isolated origin test."
#endif

/* A bounded end-of-task queue, not a second HTTP client. Never accept a
 * script via the ordinary response path. The parent checks the immutable
 * origin lease, CSP, status, redirect, MIME, byte/time budgets and SRI. */
/* Capture preparation-time fields, not the state at the end of the turn.
 * Mutation or removal after the first connected src cannot replace a pending
 * request. Keep at most four full requests; failures need only a target id
 * and an ordering ticket. A node can enqueue once in its lifetime. */
typedef struct { unsigned node,order;const TrialQuery *request; } DynamicEntry;
static DynamicEntry dynamic_queue[NODES];
static TrialQuery dynamic_requests[TRIAL_PROGRAMS];
static unsigned dynamic_started[NODES],dynamic_count,dynamic_bytes,dynamic_head,dynamic_tail;
static void dynamic_inert(unsigned id){dynamic_started[id]=1;}
static void dynamic_copy(unsigned target,unsigned from){
    dynamic_started[target]=dynamic_started[from]||page.nodes[from].index!=ORIGINAL_ROOT;
}
static void dynamic_prepare(unsigned id){
    const JNode *n=&page.nodes[id];
    if(dynamic_started[id]||n->index!=ORIGINAL_ROOT||strcmp(n->name,"script")||
       !connected(id)||owner_of((int)id)>=0)return;
    const char *src=attr_value(id,"src"),*type=attr_value(id,"type");
    if(!src)return;
    if(type&&*type&&strcasecmp(type,"text/javascript")&&strcasecmp(type,"application/javascript"))return;
    dynamic_started[id]=1;
    if(attr_value(id,"nomodule")||dynamic_tail>=NODES)return;
    DynamicEntry *entry=&dynamic_queue[dynamic_tail++];
    *entry=(DynamicEntry){.node=id,.order=++broker_order};
    const char *integrity=attr_value(id,"integrity");
    if(!*src||strlen(src)>=TRIAL_URL||strpbrk(src,"\\\r\n\t")||
       attr_value(id,"crossorigin")||dynamic_count>=TRIAL_PROGRAMS||
       page.scripts+dynamic_count>=SCRIPT_LIMIT||
       (integrity&&strlen(integrity)>=sizeof dynamic_requests[0].integrity))return;
    TrialQuery *q=&dynamic_requests[dynamic_count++];
    *q=(TrialQuery){.abi=SCRIPT_ABI,.document_id=page.document_id,.kind=TRIAL_SCRIPT};
    memcpy(q->target,src,strlen(src)+1);
    if(integrity)memcpy(q->integrity,integrity,strlen(integrity)+1);
    entry->request=q;
}
static void dynamic_attach(unsigned id){
    if(!connected(id)||owner_of((int)id)>=0)return;
    /* Insertion of an assembled subtree prepares its scripts in tree order. */
    dynamic_prepare(id);
    unsigned at=0;int child;
    while((child=child_after(id,at,page.count,0))>=0){
        at=page.nodes[child].order;dynamic_attach((unsigned)child);
    }
}
static int dynamic_current=-1;
static JSValue current_script(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    (void)self;(void)argc;(void)argv;(void)op;
    return dynamic_current<0?JS_NULL:JS_DupValue(c,elements[dynamic_current]);
}
static int dynamic_begin(JSContext *c,JSValue doc){
    JSAtom key=JS_NewAtom(c,"currentScript");
    JSValue get=JS_NewCFunctionMagic(c,current_script,"currentScript",0,JS_CFUNC_generic_magic,0);
    int rc=JS_DefinePropertyGetSet(c,doc,key,get,JS_UNDEFINED,JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,key);dynamic_bytes=page.offsets[page.scripts];
    return rc<0;
}
static JSValue dynamic_property(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    static const char *fields[]={"src","type","integrity","crossorigin","nomodule"};
    int id=node_id(self),key=op%100;
    if(id<0||strcmp(page.nodes[id].name,"script")||key<0||key>4)
        return JS_ThrowTypeError(c,"Expected a script");
    const char *name=fields[key];
    if(op<100){
        const char *value=attr_value((unsigned)id,name);
        if(key==4)return JS_NewBool(c,value!=NULL);
        if(key==3&&!value)return JS_NULL;
        if(!key&&value){
            g_autofree char *url=resolve_url(page.address,value);
            if(url)return JS_NewString(c,url);
        }
        return JS_NewString(c,value?value:"");
    }
    if(!argc)return JS_ThrowTypeError(c,"Missing script attribute");
    size_t len=0;const char *text=NULL;
    if(key!=4&&!(key==3&&JS_IsNull(argv[0]))){
        text=JS_ToCStringLen(c,&len,argv[0]);if(!text)return JS_EXCEPTION;
        if(memchr(text,0,len)){
            JS_FreeCString(c,text);return JS_ThrowTypeError(c,"Invalid script attribute");
        }
    }
    const char *value=key==4?(JS_ToBool(c,argv[0])?"":NULL):text;
    int result=write_attr(c,(unsigned)id,attr_lookup((unsigned)id,"",name),"",name,value);
    JS_FreeCString(c,text);return result?JS_EXCEPTION:JS_UNDEFINED;
}
static void dynamic_element(JSContext *c,JSValue obj){
    const char *props[]={"src","type","integrity","crossOrigin","noModule"};
    for(int k=0;k<5;k++)media_getset(c,obj,props[k],dynamic_property,k,1);
}
static int dynamic_event(JSContext *c,JSRuntime *rt,unsigned id,int ok){
    JSValue ev=new_event(c,ok?"load":"error",0,0,0,0);
    if(JS_IsException(ev))return -1;
    EventState *state=event_state(ev);
    if(state)state->trusted=1;
    JSValue ret=dispatch(c,elements[id],ev);
    JS_FreeValue(c,ev);int fail=JS_IsException(ret);JS_FreeValue(c,ret);
    return fail||jobs(c,rt)||interrupt(rt,NULL)?-1:0;
}
static int dynamic_load(JSContext *c,JSRuntime *rt,unsigned step,const DynamicEntry *entry){
    unsigned id=entry->node;
    if(!entry->request)return dynamic_event(c,rt,id,0);
    TrialQuery q=*entry->request;q.step=step;q.id=++fetch_sent;
    TrialResult r={0};
    if(transfer(&q,sizeof q,1)||transfer(&r,offsetof(TrialResult,data),0))return -1;
    if(r.abi!=SCRIPT_ABI||r.kind!=TRIAL_SCRIPT||r.id!=q.id||r.step!=step||
       r.document_id!=page.document_id||r.bytes>TRIAL_SCRIPT_MAX||r.total||r.cors||r.redirected>1||
       !memchr(r.url,0,sizeof r.url)||!memchr(r.mime,0,sizeof r.mime))return -1;
    if(!r.status){
        if(r.bytes||clock_gettime(CLOCK_MONOTONIC,&start))return -1;
        return dynamic_event(c,rt,id,0);
    }
    if(r.status!=200||!r.bytes||r.bytes>=PROGRAM-dynamic_bytes||
       (strcasecmp(r.mime,"text/javascript")&&strcasecmp(r.mime,"application/javascript")))return -1;
    g_autofree char *text=g_try_malloc(r.bytes+1);
    if(!text||transfer(text,r.bytes,0)||memchr(text,0,r.bytes))return -1;
    text[r.bytes]=0;dynamic_bytes+=r.bytes+1;
    if(clock_gettime(CLOCK_MONOTONIC,&start))return -1;
    dynamic_current=(int)id;
    JSValue value=JS_Eval(c,text,r.bytes,r.url,JS_EVAL_TYPE_GLOBAL);
    dynamic_current=-1;
    int error=JS_IsException(value);
    JS_FreeValue(c,value);
    if(error&&report_pending(c,r.url)<0)return -1;
    if(jobs(c,rt)||interrupt(rt,NULL))return -1;
    return dynamic_event(c,rt,id,1);
}
#endif
