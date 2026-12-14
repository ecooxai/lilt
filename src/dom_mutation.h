#ifndef LILT_DOM_MUTATION_H
#define LILT_DOM_MUTATION_H
/* Page-scoped registrations. No observer, node pointer or record crosses the
 * script boundary. A single microtask drains the pending observer set in
 * first-enqueued order; mutations from a callback can enqueue another turn. */
enum { MO_MAX=48, MO_WATCH=128, MO_FILTER=24, MO_QUEUE=256,
       MO_ATTR=1, MO_DATA=2, MO_CHILD=4, MO_SUBTREE=8, MO_ATTR_OLD=16,
       MO_DATA_OLD=32, MO_FILTERED=64 };
typedef struct {
    int watch,root,flags,filters;
    unsigned serial;
    char names[MO_FILTER][96];
    unsigned char removed[(NODES+7)/8];
} MoWatch;
typedef struct {
    JSValue object,callback,records[MO_QUEUE];
    unsigned length;
    int pending;
} MoObserver;
static MoWatch mo_reg[MO_WATCH];
static MoObserver mo_list[MO_MAX];
static JSValue mo_proto,mo_record_proto,mo_nodes_proto;
static unsigned mo_count,mo_used,mo_active,mo_waiting,mo_serial;
static int mo_pending[MO_MAX],mo_scheduled;
static JSAtom params_it;
static JSValue params_array;

static int mo_owner(JSValueConst self){
    for(unsigned i=0;i<mo_count;i++)if(identical(mo_list[i].object,self))return (int)i;
    return -1;
}
static JSValue mo_ctor(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    if(mode)return JS_ThrowTypeError(c,"Illegal constructor");
    if(!argc||!JS_IsFunction(c,args[0]))return JS_ThrowTypeError(c,"Expected a callback");
    JSValue proto=JS_GetPropertyStr(c,self,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue object=JS_NewObjectProto(c,JS_IsObject(proto)?proto:mo_proto);
    JS_FreeValue(c,proto);
    if(JS_IsException(object))return object;
    if(mo_count>=MO_MAX){JS_FreeValue(c,object);return JS_ThrowRangeError(c,"Observer budget exhausted");}
    MoObserver *o=mo_list+mo_count++;
    o->object=JS_DupValue(c,object);o->callback=JS_DupValue(c,args[0]);
    return object;
}
static void mo_clear(JSContext *c,MoObserver *o){
    for(unsigned j=0;j<o->length;j++)JS_FreeValue(c,o->records[j]);
    o->length=0;
}
static JSValue mo_take(JSContext *c,MoObserver *o){
    JSValue records=JS_NewArray(c);
    if(JS_IsException(records))return records;
    for(unsigned j=0;j<o->length;j++)
        if(JS_DefinePropertyValueUint32(c,records,j,JS_DupValue(c,o->records[j]),JS_PROP_C_W_E)<0){
            JS_FreeValue(c,records);return JS_EXCEPTION;
        }
    mo_clear(c,o);return records;
}
static JSValue mo_deliver(JSContext *c,int argc,JSValueConst *args){
    (void)argc;(void)args;
    int snapshot[MO_MAX];unsigned n=mo_waiting;
    unsigned char slots[NODES];
    memcpy(slots,slot_dirty,sizeof slots);memset(slot_dirty,0,sizeof slot_dirty);
    memcpy(snapshot,mo_pending,n*sizeof *snapshot);
    mo_waiting=0;mo_scheduled=0;
    for(unsigned i=0;i<n;i++)mo_list[snapshot[i]].pending=0;
    for(unsigned i=0;i<n;i++){
        int k=snapshot[i];MoObserver *o=mo_list+k;
        for(unsigned j=0;j<mo_used;j++)if(mo_reg[j].flags&&mo_reg[j].watch==k)
            memset(mo_reg[j].removed,0,sizeof mo_reg[j].removed);
        if(!o->length)continue;
        JSValue records=mo_take(c,o);
        if(JS_IsException(records))return JS_EXCEPTION;
        JSValueConst argv[2]={records,o->object};
        JSValue ret=JS_Call(c,o->callback,o->object,2,argv);
        JS_FreeValue(c,records);
        if(JS_IsException(ret)){
            if(report_pending(c,page.address)<0)return JS_ThrowRangeError(c,"Observer callback failed");
        }else JS_FreeValue(c,ret);
    }
    return deliver_slots(c,slots);
}
static int mo_schedule_turn(JSContext *c){
    if(!mo_scheduled){
        if(JS_EnqueueJob(c,mo_deliver,0,NULL)<0)return -1;
        mo_scheduled=1;
    }
    return 0;
}
static int mo_schedule(JSContext *c,int k){
    if(mo_schedule_turn(c)<0)return -1;
    if(!mo_list[k].pending){
        mo_list[k].pending=1;mo_pending[mo_waiting++]=k;
    }
    return 0;
}
/* Pull only the bounded number of items we can represent. Do not materialize
 * a potentially very large arbitrary iterable just to reject it afterwards. */
static int mo_filter(JSContext *c,JSValueConst v,MoWatch *r){
    if(!JS_IsObject(v)){JS_ThrowTypeError(c,"Expected attributeFilter sequence");return -1;}
    JSValue next=JS_UNDEFINED,it=JS_UNDEFINED,fn=JS_GetProperty(c,v,params_it);
    int rc=-1;
    if(JS_IsException(fn))goto done;
    if(!JS_IsFunction(c,fn)){JS_ThrowTypeError(c,"Expected iterable attributeFilter");goto done;}
    it=JS_Call(c,fn,v,0,NULL);if(JS_IsException(it))goto done;
    if(!JS_IsObject(it)){JS_ThrowTypeError(c,"Expected iterator object");goto done;}
    next=JS_GetPropertyStr(c,it,"next");if(JS_IsException(next))goto done;
    for(int j=0;j<=MO_FILTER;j++){
        JSValue value=JS_Call(c,next,it,0,NULL);if(JS_IsException(value))break;
        if(!JS_IsObject(value)){
            JS_FreeValue(c,value);JS_ThrowTypeError(c,"Expected iterator result");break;
        }
        int end=bool_property(c,value,"done");
        if(end){JS_FreeValue(c,value);if(end>0)rc=0;break;}
        if(j==MO_FILTER){
            JS_FreeValue(c,value);JS_ThrowRangeError(c,"Attribute filter too long");break;
        }
        JSValue entry=JS_GetPropertyStr(c,value,"value");JS_FreeValue(c,value);
        if(JS_IsException(entry))break;
        size_t len=0;const char *s=JS_ToCStringLen(c,&len,entry);JS_FreeValue(c,entry);
        if(!s)break;
        if(len<sizeof r->names[0]&&!memchr(s,0,len))memcpy(r->names[r->filters++],s,len+1);
        JS_FreeCString(c,s);
    }
done:
    JS_FreeValue(c,next);JS_FreeValue(c,it);JS_FreeValue(c,fn);return rc;
}
/* Web IDL dictionary members in lexicographic order. Present false is
 * distinct from an absent key for attributeOldValue/characterDataOldValue. */
static int mo_options(JSContext *c,JSValueConst options,MoWatch *r){
    const char *keys[]={"attributeFilter","attributeOldValue","attributes",
                       "characterData","characterDataOldValue","childList","subtree"};
    const int bits[]={MO_FILTERED,MO_ATTR_OLD,MO_ATTR,MO_DATA,MO_DATA_OLD,MO_CHILD,MO_SUBTREE};
    unsigned present=0;
    for(int k=0;k<7;k++){
        JSValue v=JS_GetPropertyStr(c,options,keys[k]);
        if(JS_IsException(v))return -1;
        if(JS_IsUndefined(v))continue;
        present|=bits[k];
        if(k>0){
            int yes=JS_ToBool(c,v);JS_FreeValue(c,v);
            if(yes<0)return -1;
            if(yes)r->flags|=bits[k];
            continue;
        }
        int rc=mo_filter(c,v,r);JS_FreeValue(c,v);
        if(rc<0)return -1;
        r->flags|=MO_FILTERED;
    }
    if(!(present&MO_ATTR)&&(present&(MO_FILTERED|MO_ATTR_OLD)))r->flags|=MO_ATTR;
    if(!(present&MO_DATA)&&(present&MO_DATA_OLD))r->flags|=MO_DATA;
    if(!(r->flags&(MO_ATTR|MO_CHILD|MO_DATA))||
       (!(r->flags&MO_ATTR)&&(r->flags&(MO_FILTERED|MO_ATTR_OLD)))||
       (!(r->flags&MO_DATA)&&(r->flags&MO_DATA_OLD))){
        JS_ThrowTypeError(c,"Incompatible mutation options");return -1;
    }
    return 0;
}
static JSValue mo_method(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int k=mo_owner(self);
    if(k<0)return JS_ThrowTypeError(c,"Not a MutationObserver");
    if(mode==2)return mo_take(c,mo_list+k);
    if(mode==1){
        for(unsigned i=0;i<mo_used;i++)if(mo_reg[i].flags&&mo_reg[i].watch==k){
            mo_reg[i].flags=0;mo_active--;
        }
        mo_clear(c,mo_list+k);return JS_UNDEFINED;
    }
    if(argc<2||!JS_IsObject(args[1]))return JS_ThrowTypeError(c,"Expected a node and mutation options");
    int target=identical(args[0],ev_doc)?NODES:node_id(args[0]);
    if(target<0)return JS_ThrowTypeError(c,"Expected a node");
    MoWatch r={.watch=k,.root=target};
    if(mo_options(c,args[1],&r)<0)return JS_EXCEPTION;
    unsigned slot=mo_used;
    for(unsigned i=0;i<mo_used;i++){
        if(!mo_reg[i].flags){if(slot==mo_used)slot=i;continue;}
        if(mo_reg[i].watch==k&&mo_reg[i].root==target){slot=i;break;}
    }
    if(slot>=MO_WATCH)return JS_ThrowRangeError(c,"Too many observation targets");
    if(slot==mo_used)mo_used++;
    if(!mo_reg[slot].flags){r.serial=++mo_serial;mo_active++;}
    else r.serial=mo_reg[slot].serial;
    mo_reg[slot]=r;return JS_UNDEFINED;
}
static JSValue mo_node(JSContext *c,int id){
    return id<0?JS_NULL:JS_DupValue(c,id==NODES?ev_doc:elements[id]);
}
static JSValue mo_item(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)mode;
    uint32_t i;
    if(!argc)return JS_ThrowTypeError(c,"Missing node index");
    if(JS_ToUint32(c,&i,args[0]))return JS_EXCEPTION;
    JSValue item=JS_GetPropertyUint32(c,self,i);
    return JS_IsUndefined(item)?JS_NULL:item;
}
static JSValue mo_nodes(JSContext *c,const int *ids,unsigned count){
    JSValue out=JS_NewObjectProto(c,mo_nodes_proto);
    if(JS_IsException(out))return out;
    for(unsigned j=0;j<count;j++){
        if(JS_DefinePropertyValueUint32(c,out,j,mo_node(c,ids[j]),JS_PROP_ENUMERABLE)<0)goto fail;
    }
    if(JS_DefinePropertyValueStr(c,out,"length",JS_NewUint32(c,count),JS_PROP_ENUMERABLE)<0)goto fail;
    return out;
fail:
    JS_FreeValue(c,out);return JS_EXCEPTION;
}
static int mo_field(JSContext *c,JSValue o,const char *key,JSValue val){
    return JS_IsException(val)||JS_DefinePropertyValueStr(c,o,key,val,JS_PROP_ENUMERABLE)<0;
}
static int mo_matches(const MoWatch *r,int target){
    if(target==r->root)return 1;
    if(!(r->flags&MO_SUBTREE))return 0;
    for(unsigned hops=0;(unsigned)target<page.count&&hops<page.count;hops++){
        if(r->removed[target/8]&(1u<<(target%8)))return (int)hops+1;
        uint32_t parent=page.nodes[target].parent;
        if(parent==ORIGINAL_ROOT)return r->root==NODES?(int)hops+2:0;
        if(parent==(unsigned)r->root&&parent<page.count)return (int)hops+2;
        if(parent>=page.count)break;
        target=(int)parent;
    }
    return 0;
}
#if LILT_FILE_CLASSIC
/* This counter invalidates local style reads even without subscriptions. */
static uint64_t style_generation=1;
#endif
static int mo_queue(JSContext *c,int target,int type,const char *name,const char *ns,const char *old,
                    const int *plus,unsigned adds,const int *minus,unsigned removes,int prev,int next){
#if LILT_FILE_CLASSIC
    style_generation++;
#endif
    if(type==MO_CHILD&&slot_node(target)&&!slot_first[target]&&shadow_is_root(shadow_tree_root(target))){
        for(unsigned j=0;j<adds;j++)if(slottable(plus[j]))slot_dirty[target]=1;
        for(unsigned j=0;j<removes;j++)if(slottable(minus[j]))slot_dirty[target]=1;
        if(slot_dirty[target]&&mo_schedule_turn(c)<0)return -1;
    }
    if(!mo_active)return 0;
    int notify[MO_MAX]={0},order[MO_MAX],count=0,rank[MO_MAX]={0};
    unsigned stamp[MO_MAX]={0};
    for(unsigned i=0;i<mo_used;i++){
        MoWatch *r=mo_reg+i;
        if(!r->flags)continue;
        int depth=mo_matches(r,target);if(!depth)continue;
        if(removes&&(r->flags&MO_SUBTREE)){
            /* Keep descendants reachable until this observer's next delivery,
             * including when the parent removal itself has no matching record. */
            for(unsigned j=0;j<removes;j++)r->removed[minus[j]/8]|=1u<<(minus[j]%8);
            if(!rank[r->watch])order[count++]=r->watch;
            if(!rank[r->watch]||depth<rank[r->watch]||(depth==rank[r->watch]&&r->serial<stamp[r->watch])){
                rank[r->watch]=depth;stamp[r->watch]=r->serial;
            }
        }
        if(!(r->flags&type))continue;
        if(type==MO_ATTR&&(r->flags&MO_FILTERED)){
            if(ns&&*ns)continue;
            int match=0;
            for(int j=0;j<r->filters;j++)if(!strcmp(name,r->names[j])){match=1;break;}
            if(!match)continue;
        }
        if(!rank[r->watch])order[count++]=r->watch;
        if(!rank[r->watch]||depth<rank[r->watch]||(depth==rank[r->watch]&&r->serial<stamp[r->watch])){
            rank[r->watch]=depth;stamp[r->watch]=r->serial;
        }
        notify[r->watch]|=r->flags;
    }
    /* Traversal is target first, then each inclusive ancestor, registrations
     * in original order within a target, regardless of a reused slot. */
    for(int j=1;j<count;j++){
        int k=order[j],at=j;
        while(at>0){
            int b=order[at-1];
            if(rank[b]<rank[k]||(rank[b]==rank[k]&&stamp[b]<=stamp[k]))break;
            order[at]=b;at--;
        }
        order[at]=k;
    }
    for(int j=0;j<count;j++){
        int k=order[j];MoObserver *obs=mo_list+k;
        if(!notify[k]){if(mo_schedule(c,k)<0)return -1;continue;}
        if(obs->length==MO_QUEUE){JS_ThrowRangeError(c,"Mutation queue full");return -1;}
        int include=type==MO_ATTR?(notify[k]&MO_ATTR_OLD):type==MO_DATA?(notify[k]&MO_DATA_OLD):0;
        JSValue o=JS_NewObjectProto(c,mo_record_proto);
        if(JS_IsException(o))return -1;
        const char *kind=type==MO_ATTR?"attributes":type==MO_DATA?"characterData":"childList";
        if(mo_field(c,o,"type",JS_NewString(c,kind))||mo_field(c,o,"target",mo_node(c,target))||
           mo_field(c,o,"addedNodes",mo_nodes(c,plus,adds))||mo_field(c,o,"removedNodes",mo_nodes(c,minus,removes))||
           mo_field(c,o,"previousSibling",mo_node(c,prev))||mo_field(c,o,"nextSibling",mo_node(c,next))||
           mo_field(c,o,"attributeName",name?JS_NewString(c,name):JS_NULL)||
           mo_field(c,o,"attributeNamespace",ns&&*ns?JS_NewString(c,ns):JS_NULL)||
           mo_field(c,o,"oldValue",old&&include?JS_NewString(c,old):JS_NULL)||
           mo_schedule(c,k)<0){JS_FreeValue(c,o);return -1;}
        obs->records[obs->length++]=o;
    }
    return 0;
}
static int mo_begin(JSContext *c,JSValue global){
    mo_proto=JS_NewObject(c);mo_record_proto=JS_NewObject(c);mo_nodes_proto=JS_NewObject(c);
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);
    JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    const char *names[]={"MutationObserver","MutationRecord","NodeList"};
    JSValueConst proto[]={mo_proto,mo_record_proto,mo_nodes_proto};
    for(int i=0;i<3;i++){
        JSValue ctor=JS_NewCFunctionMagic(c,mo_ctor,names[i],i?0:1,JS_CFUNC_constructor_magic,i);
        if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,proto[i])<0||
           JS_DefinePropertyValue(c,proto[i],key,JS_NewString(c,names[i]),JS_PROP_CONFIGURABLE)<0){
            JS_FreeValue(c,ctor);JS_FreeAtom(c,key);return -1;
        }
        JS_SetPropertyStr(c,global,names[i],ctor);
    }
    JS_FreeAtom(c,key);
    method(c,mo_proto,"observe",mo_method,1,0);
    method(c,mo_proto,"disconnect",mo_method,0,1);
    method(c,mo_proto,"takeRecords",mo_method,0,2);
    method(c,mo_nodes_proto,"item",mo_item,1,0);
    JSValue p=JS_GetPropertyStr(c,params_array,"prototype");
    const char *methods[]={"forEach","keys","values","entries"};
    for(int i=0;i<4;i++)JS_SetPropertyStr(c,mo_nodes_proto,methods[i],JS_GetPropertyStr(c,p,methods[i]));
    JS_DefinePropertyValue(c,mo_nodes_proto,params_it,JS_GetProperty(c,p,params_it),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    JS_FreeValue(c,p);return 0;
}
static void mo_end(JSContext *c){
    for(unsigned i=0;i<mo_count;i++){
        mo_clear(c,mo_list+i);JS_FreeValue(c,mo_list[i].callback);JS_FreeValue(c,mo_list[i].object);
    }
    JS_FreeValue(c,mo_nodes_proto);JS_FreeValue(c,mo_record_proto);JS_FreeValue(c,mo_proto);
}
#endif
