#ifndef LILT_DOM_SHADOW_H
#define LILT_DOM_SHADOW_H
/* Native tree scopes. Distribution is recomputed after a structural edit,
 * before CE reactions run; each slottable belongs to at most one slot. */
static JSValue shadow_proto;
static int slot_node(int i){
    return (unsigned)i<page.count&&!strcmp(page.nodes[i].name,"slot");
}
static int slottable(int i){
    if((unsigned)i>=page.count)return 0;
    int k=node_kind(page.nodes[i].name);return k==1||k==3;
}
static int shadow_make(JSContext *c,int host,ShadowState init){
    int i=make_node(c,"#document-fragment","",owner_of(host));
    if(i<0||JS_SetPrototype(c,elements[i],shadow_proto)<0)return -1;
    init.host=(unsigned)host+1;
    shadow_states[i]=init;shadow_for[host]=(unsigned)i+1;shadow_count++;
    return i;
}
static JSValue deliver_slots(JSContext *c,const unsigned char *pending){
    for(unsigned i=0;i<page.count;i++)if(pending[i]){
        JSValue e=new_event(c,"slotchange",0,1,0,0);
        if(JS_IsException(e))return JS_EXCEPTION;
        EventState *state=event_state(e);if(state)state->trusted=1;
        JSValue res=dispatch(c,elements[i],e);JS_FreeValue(c,e);
        if(JS_IsException(res))return JS_EXCEPTION;
        JS_FreeValue(c,res);
    }
    return JS_UNDEFINED;
}
static int shadow_sync(JSContext *c){
    if(!shadow_count)return 0;
    unsigned old_first[NODES],old_next[NODES];
    memcpy(old_first,slot_first,sizeof slot_first);memcpy(old_next,slot_next,sizeof slot_next);
    memset(slot_for,0,sizeof slot_for);memset(slot_first,0,sizeof slot_first);memset(slot_next,0,sizeof slot_next);
    for(unsigned root=0;root<page.count;root++){
        if(!shadow_is_root((int)root))continue;
        unsigned host=shadow_states[root].host-1;
        if(ensure_leaf(c,(int)host)<0||ensure_leaf(c,(int)root)<0)return -1;
        if(packed_id[root])unpack_leaf(packed_id[root]-1);
        if(packed_id[host])unpack_leaf(packed_id[host]-1);
        /* First named slot in tree order wins. Walk this scope only, never
         * the attached shadow of another element found below the root. */
        int slots[NODES],count=0,at=child_after(root,0,page.count,0);
        for(unsigned seen=0;at>=0&&seen<page.count;seen++){
            if(slot_node(at))slots[count++]=at;
            int next=child_after((unsigned)at,0,page.count,0);
            while(next<0&&(unsigned)at!=root){
                next=near_node(at,1);at=(int)page.nodes[at].parent;
                if((unsigned)at>=page.count)break;
            }
            at=next;
        }
        for(unsigned child=0;child<page.count;child++){
            if(page.nodes[child].parent!=host||!slottable((int)child))continue;
            const char *name=attr_value(child,"slot");if(!name)name="";
            int slot=-1;
            for(int j=0;j<count;j++){
                int s=slots[j];
                if(shadow_states[root].manual){
                    if(manual_slot[child]!=(unsigned)s+1)continue;
                }else{
                    const char *match=attr_value((unsigned)s,"name");
                    if(strcmp(name,match?match:""))continue;
                }
                slot=s;break;
            }
            if(slot<0)continue;
            slot_for[child]=(unsigned)slot+1;
            unsigned *link=&slot_first[slot];
            while(*link&&shadow_paint_order(*link-1)<shadow_paint_order(child))link=&slot_next[*link-1];
            slot_next[child]=*link;*link=child+1;
        }
    }
    for(unsigned s=0;s<page.count;s++)if(slot_node((int)s)){
        unsigned a=old_first[s],b=slot_first[s];
        while(a&&a==b){a=old_next[a-1];b=slot_next[b-1];}
        if(a!=b)slot_dirty[s]=1;
        if(slot_dirty[s]&&mo_schedule_turn(c)<0)return -1;
    }
    return 0;
}
static int shadow_parse(JSContext *c,unsigned original){
    for(unsigned i=0;i<original;i++){
        JNode *n=&page.nodes[i];
        if(strcmp(n->name,"template"))continue;
        const char *v=attr_value(i,"shadowrootmode");unsigned h=n->parent;
        if(!v||(strcasecmp(v,"open")&&strcasecmp(v,"closed"))||h>=original||shadow_for[h]||
           !shadow_host_tag(page.nodes[h].name))continue;
        ShadowState spec={.closed=!strcasecmp(v,"closed"),.declarative=1,
            .clonable=attr_value(i,"shadowrootclonable")!=NULL,
            .serializable=attr_value(i,"shadowrootserializable")!=NULL,
            .delegates_focus=attr_value(i,"shadowrootdelegatesfocus")!=NULL};
        int id=shadow_make(c,(int)h,spec);
        if(id<0)return -1;
        n->parent=DETACHED;
        int content=(int)template_fragment[i]-1;
        if(content>=0)for(unsigned j=0;j<original;j++)if(page.nodes[j].parent==(unsigned)content){
            page.nodes[j].parent=(unsigned)id;owner[j]=owner_of((int)h);
        }
    }
    return shadow_sync(c);
}
static JSValue attach_shadow(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    (void)op;
    int host=node_id(self);
    if(host<0||node_kind(page.nodes[host].name)!=1||argc<1||!JS_IsObject(args[0]))
        return JS_ThrowTypeError(c,"Expected an element and shadow options");
    char mode[32]={0},assignment[32]="named";
    int clonable=bool_property(c,args[0],"clonable");
    if(clonable<0)return JS_EXCEPTION;
    int focus=bool_property(c,args[0],"delegatesFocus");
    if(focus<0)return JS_EXCEPTION;
    if(property(c,args[0],"mode",mode,sizeof mode)!=1||(strcmp(mode,"open")&&strcmp(mode,"closed")))
        return JS_ThrowTypeError(c,"Expected open or closed shadow mode");
    int serializable=bool_property(c,args[0],"serializable");
    if(serializable<0)return JS_EXCEPTION;
    if(property(c,args[0],"slotAssignment",assignment,sizeof assignment)<0||
       (strcmp(assignment,"named")&&strcmp(assignment,"manual")))
        return JS_ThrowTypeError(c,"Invalid slotAssignment");
    int closed=!strcmp(mode,"closed"),old=shadow_root_id(host);
    if(!shadow_host_tag(page.nodes[host].name)||
       (old>=0&&(!shadow_states[old].declarative||shadow_states[old].closed!=closed)))
        return throw_dom(c,"NotSupportedError","Element cannot host that shadow root");
    int begin=ce_queued,id=old;
    if(old>=0){
        shadow_states[old].declarative=0;
        if(swap_children(c,old,NULL,0,0)<0)return JS_EXCEPTION;
    }else{
        ShadowState init={.closed=closed,.clonable=clonable,.serializable=serializable,
                          .manual=!strcmp(assignment,"manual"),.delegates_focus=focus};
        id=shadow_make(c,host,init);if(id<0)return JS_EXCEPTION;
    }
    return ce_result(c,begin,JS_DupValue(c,elements[id]));
}
static JSValue shadow_read(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int field){
    (void)argc;(void)argv;
    int i=node_id(self);if(i<0)return JS_ThrowTypeError(c,"Expected a node");
    if(field==0){
        int id=shadow_root_id(i);
        return id<0||shadow_states[id].closed?JS_NULL:JS_DupValue(c,elements[id]);
    }
    if(field==1){
        int slot=(int)slot_for[i]-1;if(slot<0)return JS_NULL;
        int root=shadow_tree_root(slot);
        if(!shadow_is_root(root)||shadow_states[root].closed)return JS_NULL;
        return JS_DupValue(c,elements[slot]);
    }
    if(!shadow_is_root(i))return JS_ThrowTypeError(c,"Expected a shadow root");
    ShadowState *s=shadow_states+i;
    switch(field){
    case 2:return JS_DupValue(c,elements[s->host-1]);
    case 3:return JS_NewString(c,s->closed?"closed":"open");
    case 4:return JS_NewBool(c,s->clonable);
    case 5:return JS_NewBool(c,s->serializable);
    case 6:return JS_NewBool(c,s->delegates_focus);
    case 7:return JS_NewString(c,s->manual?"manual":"named");
    default:return JS_NULL;
    }
}
static int assigned_collect(JSContext *c,int slot,int flatten,int only,JSValue out,unsigned *n,unsigned depth){
    if(depth>=64){JS_ThrowRangeError(c,"Slot nesting limit");return -1;}
    if(!shadow_is_root(shadow_tree_root(slot)))return 0;
    int fallback=flatten&&!slot_first[slot];
    if(fallback&&ensure_leaf(c,slot)<0)return -1;
    int i=fallback?child_after((unsigned)slot,0,page.count,0):(int)slot_first[slot]-1;
    for(;i>=0;i=fallback?near_node(i,1):(int)slot_next[i]-1){
        if(!slottable(i))continue;
        if(flatten&&slot_node(i)&&shadow_is_root(shadow_tree_root(i))){
            if(assigned_collect(c,i,flatten,only,out,n,depth+1)<0)return -1;
        }else if(!only||node_kind(page.nodes[i].name)==1){
            if(*n>=NODES){JS_ThrowRangeError(c,"Slot list limit");return -1;}
            if(JS_SetPropertyUint32(c,out,(*n)++,JS_DupValue(c,elements[i]))<0)return -1;
        }
    }
    return 0;
}
static JSValue assigned_list(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int i=node_id(self);if(!slot_node(i))return JS_ThrowTypeError(c,"Expected a slot");
    if(mode==2){
        unsigned chosen[NODES]={0},count=0;
        if(argc>NODES)return JS_ThrowRangeError(c,"Slot assignment limit");
        for(int j=0;j<argc;j++){
            int id=node_id(args[j]);if(!slottable(id))return JS_ThrowTypeError(c,"Expected a slottable node");
            if(!chosen[id])chosen[id]=++count;
        }
        for(unsigned k=0;k<page.count;k++){
            if(chosen[k]){manual_slot[k]=(unsigned)i+1;manual_order[k]=chosen[k];}
            else if(manual_slot[k]==(unsigned)i+1)manual_order[k]=manual_slot[k]=0;
        }
        return shadow_sync(c)<0?JS_EXCEPTION:JS_UNDEFINED;
    }
    int flatten=argc?bool_property(c,args[0],"flatten"):0;
    if(flatten<0)return JS_EXCEPTION;
    JSValue out=JS_NewArray(c);unsigned count=0;
    if(assigned_collect(c,i,flatten,mode,out,&count,0)<0){JS_FreeValue(c,out);return JS_EXCEPTION;}
    return out;
}
static int shadow_property(JSContext *c,JSValue obj,const char *name,JSCFunctionMagic *fn,int getter,int setter){
    JSAtom key=JS_NewAtom(c,name);
    int ok=JS_DefinePropertyGetSet(c,obj,key,JS_NewCFunctionMagic(c,fn,name,0,JS_CFUNC_generic_magic,getter),
        setter<0?JS_UNDEFINED:JS_NewCFunctionMagic(c,fn,name,1,JS_CFUNC_generic_magic,setter),
        JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
    JS_FreeAtom(c,key);return ok<0;
}
static JSValue new_character(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)self;char data[TEXT]={0};
    if(argc&&!JS_IsUndefined(args[0])&&!attr_copy(c,data,sizeof data,args[0]))return JS_EXCEPTION;
    int i=make_node(c,mode==3?"#text":"#comment",data,-1);
    return i<0?JS_EXCEPTION:JS_DupValue(c,elements[i]);
}
static JSValue parser_new(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)argc;(void)args;(void)mode;
    JSValue proto=JS_GetPropertyStr(c,self,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue p=JS_NewObjectProto(c,proto);JS_FreeValue(c,proto);return p;
}
static JSValue parse_detached(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)self;(void)mode;
#if defined(LILT_ISOLATED_ENTRY) && !defined(LILT_TYPED_FIXTURE)
    return JS_ThrowTypeError(c,"TrustedHTML is required");
#endif
    if(argc<2)return JS_ThrowTypeError(c,"Expected markup and MIME type");
    char type[64];if(!attr_copy(c,type,sizeof type,args[1]))return JS_EXCEPTION;
    if(strcasecmp(type,"text/html"))return JS_ThrowTypeError(c,"Only HTML documents are available");
    JSValue d=make_doc(c,JS_UNDEFINED,0,NULL,1);if(JS_IsException(d))return JS_EXCEPTION;
    JSValue body=JS_GetPropertyStr(c,d,"body");
#ifdef LILT_TYPED_FIXTURE
    JSValue result=fragment_html(c,body,1,args,2);
#else
    JSValue result=fragment_html(c,body,1,args,1);
#endif
    JS_FreeValue(c,body);
    if(JS_IsException(result)){JS_FreeValue(c,d);return JS_EXCEPTION;}
    JS_FreeValue(c,result);return d;
}
static int shadow_begin(JSContext *c,JSValue global){
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    int bad=ce_interface(c,global,key,"ShadowRoot",&shadow_proto,fragment_proto,0);
    JS_FreeAtom(c,key);if(bad)return -1;
    if(shadow_property(c,ce_element,"shadowRoot",shadow_read,0,-1)||
       shadow_property(c,ce_element,"slot",attr_idl,14,15)||
       shadow_property(c,ce_slot,"name",attr_idl,4,5)||
       shadow_property(c,ce_element,"assignedSlot",shadow_read,1,-1)||
       shadow_property(c,ce_text,"assignedSlot",shadow_read,1,-1)||
       shadow_property(c,shadow_proto,"innerHTML",fragment_html,0,1))return -1;
    const char *names[]={"host","mode","clonable","serializable","delegatesFocus","slotAssignment","activeElement"};
    for(unsigned i=0;i<sizeof names/sizeof *names;i++)if(shadow_property(c,shadow_proto,names[i],shadow_read,(int)i+2,-1))return -1;
    method(c,ce_element,"attachShadow",attach_shadow,1,0);
    method(c,ce_slot,"assignedNodes",assigned_list,0,0);
    method(c,ce_slot,"assignedElements",assigned_list,0,1);
    method(c,ce_slot,"assign",assigned_list,0,2);
    JSValue proto=JS_NewObject(c),ctor=JS_NewCFunctionMagic(c,parser_new,"DOMParser",0,JS_CFUNC_constructor_magic,0);
    method(c,proto,"parseFromString",parse_detached,2,0);
    if(JS_SetConstructor(c,ctor,proto)<0){JS_FreeValue(c,ctor);JS_FreeValue(c,proto);return -1;}
    JS_FreeValue(c,proto);return JS_SetPropertyStr(c,global,"DOMParser",ctor)<0?-1:0;
}
static void shadow_end(JSContext *c){JS_FreeValue(c,shadow_proto);}
#endif
