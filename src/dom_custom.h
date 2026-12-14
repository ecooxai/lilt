#ifndef LILT_DOM_CUSTOM_H
#define LILT_DOM_CUSTOM_H
static int ce_find(const char *name){
    for(int i=0;i<ce_size;i++)if(!strcmp(name,ce_types[i].name))return i;
    return -1;
}
static int ce_identify(JSValueConst ctor){
    for(int i=0;i<ce_size;i++)if(identical(ce_types[i].ctor,ctor))return i;
    return -1;
}
static int ce_queue(JSContext *c,int id,int kind){
    if(ce_queued>=CE_TASKS){JS_ThrowRangeError(c,"Custom element reaction budget");return -1;}
    ce_tasks[ce_queued++]=(CeTask){id,kind};return 0;
}
/* Snapshot the subtree in tree order before invoking any page callback. */
static int ce_scan(JSContext *c,int root,int kind,int filter){
    int i=root<0?child_after(ORIGINAL_ROOT,0,page.count,0):root;
    unsigned visited=0;
    while(i>=0&&visited++<page.count){
        CeInstance *node=ce_instances+i;
        if(node->state==CE_CUSTOM&&kind!=CE_ACTIVATE){
            CeType *spec=ce_types+node->index;
            if(JS_IsFunction(c,spec->callback[kind])&&ce_queue(c,i,kind))return -1;
        }else if(node->state==CE_NEW&&kind!=CE_DISCONNECTED&&strchr(page.nodes[i].name,'-')){
            int type=ce_find(page.nodes[i].name);
            if(type>=0&&(filter<0||filter==type)&&ce_queue(c,i,CE_ACTIVATE))return -1;
        }
        int next=shadow_root_id(i);
        if(next<0)next=child_after((unsigned)i,0,page.count,0);
        while(next<0&&i!=root){
            unsigned p=shadow_parent(i);
            next=shadow_is_root(i)?child_after(p,0,page.count,0):near_node(i,1);
            if(p>=page.count)break;
            i=(int)p;
        }
        i=next;
    }
    return 0;
}
static int ce_call(JSContext *c,int i,int kind,int argc,JSValueConst *args){
    CeInstance *node=ce_instances+i;
    if(node->state!=CE_CUSTOM)return 0;
    JSValue fn=ce_types[node->index].callback[kind];
    if(!JS_IsFunction(c,fn))return 0;
    if(ce_callbacks>=CE_DEPTH){JS_ThrowRangeError(c,"Custom element callback depth");return -1;}
    ce_callbacks++;
    JSValue out=JS_Call(c,fn,elements[i],argc,args);
    int fatal=JS_IsException(out)&&report_pending(c,page.address)<0;
    ce_callbacks--;JS_FreeValue(c,out);
    if(fatal){JS_ThrowRangeError(c,"Custom callback error budget");return -1;}
    return 0;
}
/* A reaction belongs to the element, not the caller's stack. Pop the
 * current entry before invoking script: a nested reflected write must drain
 * this same element's earlier upgrade reactions before its own notification.
 * Snapshots are immutable JS strings, charged to the confined realm. */
typedef struct CeReaction {
    struct CeReaction *next;
    int kind,argc;
    JSValue args[4];
} CeReaction;
static CeReaction *ce_head[NODES],*ce_tail[NODES];
static int ce_pending;
static void ce_dispose(JSContext *c,CeReaction *r){
    for(int j=0;j<r->argc;j++)JS_FreeValue(c,r->args[j]);
    js_free(c,r);ce_pending--;
}
static void ce_clear(JSContext *c,int id){
    while(ce_head[id]){
        CeReaction *r=ce_head[id];ce_head[id]=r->next;ce_dispose(c,r);
    }
    ce_tail[id]=NULL;
}
static int ce_push(JSContext *c,int id,int kind,const char *name,const char *ns,const char *old,const char *now){
    CeType *spec=ce_types+ce_instances[id].index;
    if(!JS_IsFunction(c,spec->callback[kind]))return 0;
    if(kind==CE_ATTR){
        int j=0;while(j<spec->count&&strcmp(name,spec->observed[j]))j++;
        if(j==spec->count)return 0;
    }
    if(ce_pending>=CE_TASKS){JS_ThrowRangeError(c,"Pending custom element reactions");return -1;}
    CeReaction *r=js_mallocz(c,sizeof *r);if(!r)return -1;
    ce_pending++;r->kind=kind;
    if(kind==CE_ATTR){
        const char *values[4]={name,old,now,ns&&*ns?ns:NULL};
        for(int k=0;k<4;k++){
            r->args[k]=values[k]?JS_NewString(c,values[k]):JS_NULL;
            if(JS_IsException(r->args[k])){ce_dispose(c,r);return -1;}
            r->argc++;
        }
    }
    if(ce_tail[id])ce_tail[id]->next=r;else ce_head[id]=r;
    ce_tail[id]=r;return 1;
}
static int ce_drain(JSContext *c,int id){
    while(ce_head[id]){
        CeReaction *r=ce_head[id];
        if(!(ce_head[id]=r->next))ce_tail[id]=NULL;
        int rc=ce_call(c,id,r->kind,r->argc,r->args);ce_dispose(c,r);
        if(rc<0){ce_clear(c,id);return -1;}
    }
    return 0;
}
static int ce_attribute(JSContext *c,int id,const char *name,const char *ns,const char *old,const char *now){
    if(!ce_has_attrs((unsigned)id))return 0;
    int rc=ce_push(c,id,CE_ATTR,name,ns,old,now);
    return rc>0?ce_drain(c,id):rc;
}
/* Native HTML constructor: super() consumes the current upgrade candidate
 * at most once. Direct new RegisteredElement() creates a distinct node. */
static JSValue ce_html_ctor(JSContext *c,JSValueConst new_target,int argc,JSValueConst *args,int mode){
    (void)argc;(void)args;
    int k=ce_identify(new_target);
    if(!mode||k<0||identical(new_target,ce_intrinsic))return JS_ThrowTypeError(c,"Illegal HTML constructor");
    CeType *spec=ce_types+k;
    CeFrame *frame=NULL;
    for(int j=ce_depth-1;j>=0;j--)if(ce_frames[j].definition==k){frame=ce_frames+j;break;}
    int id;
    if(frame){
        if(frame->called)return throw_dom(c,"InvalidStateError","Element is already constructed");
        frame->called=1;id=frame->id;
    }else{
        id=make_node(c,spec->name,"",-1);if(id<0)return JS_EXCEPTION;
        ce_instances[id]=(CeInstance){CE_CUSTOM,(unsigned char)k};
    }
    if(JS_SetPrototype(c,elements[id],spec->proto)<0)return JS_EXCEPTION;
    return JS_DupValue(c,elements[id]);
}
static int ce_upgrade(JSContext *c,int id,int fresh){
    CeInstance *node=ce_instances+id;
    if(node->state!=CE_NEW)return 0;
    int type=ce_find(page.nodes[id].name);if(type<0)return 0;
    if(ce_depth>=CE_DEPTH){JS_ThrowRangeError(c,"Custom element constructor depth");return -1;}
    CeType *spec=ce_types+type;
    int was_connected=connected((unsigned)id);
    *node=(CeInstance){CE_RUNNING,(unsigned char)type};
    if(spec->count)for(unsigned j=0;j<attr_maps[id].count;j++){
        DomAttr *a=attr_maps[id].a+j;
        if(ce_push(c,id,CE_ATTR,attr_local(a),a->ns,NULL,a->value)<0)goto error;
    }
    if(was_connected&&ce_push(c,id,CE_CONNECTED,NULL,NULL,NULL,NULL)<0)goto error;
    CeFrame *frame=ce_frames+ce_depth++;
    *frame=(CeFrame){id,type,0};
    JSValue out=JS_CallConstructor(c,spec->ctor,0,NULL);
    ce_depth--;
    int broken=JS_IsException(out)||!frame->called||!identical(out,elements[id]);
    int illegal=fresh&&(attr_maps[id].count||*page.nodes[id].text||page.nodes[id].parent!=DETACHED||
                        child_after((unsigned)id,0,page.count,0)>=0);
    if(broken||illegal){
        if(!JS_IsException(out)){
            if(illegal)throw_dom(c,"NotSupportedError","A new element must start empty");
            else JS_ThrowTypeError(c,"Custom element constructor must call super and return this");
        }
        node->state=CE_FAILED;JS_FreeValue(c,out);ce_clear(c,id);
        if(report_pending(c,page.address)<0){JS_ThrowRangeError(c,"Custom constructor error budget");return -1;}
        if(fresh){
            /* The failed constructor's partially initialized instance is
             * never returned by document.createElement(). */
            return 1;
        }
        return 0;
    }
    node->state=CE_CUSTOM;JS_FreeValue(c,out);
    return ce_drain(c,id);
error:
    node->state=CE_FAILED;ce_clear(c,id);return -1;
}
static int ce_create(JSContext *c,int id){
    if(!ce_size||!strchr(page.nodes[id].name,'-')||owner_of(id)>=0)return id;
    int rc=ce_upgrade(c,id,1);
    if(rc<=0)return rc<0?-1:id;
    int replacement=make_node(c,page.nodes[id].name,"",-1);
    if(replacement<0)return -1;
    ce_instances[replacement].state=CE_FAILED;
    if(JS_SetPrototype(c,elements[replacement],ce_unknown)<0)return -1;
    return replacement;
}
static int ce_flush(JSContext *c,int begin){
    int end=ce_queued;
    for(int j=begin;j<end;j++){
        CeTask task=ce_tasks[j];
        int rc;
        if(task.kind==CE_ACTIVATE)rc=ce_upgrade(c,task.id,0);
        else{
            rc=ce_push(c,task.id,task.kind,NULL,NULL,NULL,NULL);
            if(rc>0)rc=ce_drain(c,task.id);
        }
        if(rc<0){ce_queued=begin;return -1;}
    }
    ce_queued=begin;return 0;
}
static void ce_release(JSContext *c,CeType *spec){
    for(int i=0;i<CE_COUNT;i++)JS_FreeValue(c,spec->callback[i]);
    JS_FreeValue(c,spec->proto);JS_FreeValue(c,spec->ctor);
}
static int ce_callbacks_read(JSContext *c,CeType *spec){
    static const char *keys[]={"connectedCallback","disconnectedCallback","adoptedCallback",
                               "attributeChangedCallback","connectedMoveCallback"};
    spec->proto=JS_GetPropertyStr(c,spec->ctor,"prototype");
    if(JS_IsException(spec->proto))return -1;
    if(!JS_IsObject(spec->proto)){JS_ThrowTypeError(c,"Expected a prototype");return -1;}
    for(int j=0;j<CE_COUNT;j++){
        JSValue v=JS_GetPropertyStr(c,spec->proto,keys[j]);
        if(JS_IsException(v))return -1;
        if(!JS_IsUndefined(v)&&!JS_IsFunction(c,v)){
            JS_FreeValue(c,v);JS_ThrowTypeError(c,"Expected a lifecycle callback");return -1;
        }
        spec->callback[j]=v;
    }
    if(!JS_IsFunction(c,spec->callback[CE_ATTR]))return 0;
    JSValue list=JS_GetPropertyStr(c,spec->ctor,"observedAttributes");
    if(JS_IsException(list))return -1;
    if(JS_IsUndefined(list))return 0;
    /* The same Web IDL sequence conversion as attributeFilter: iterate once,
     * no observer registration, and retain only representable names. */
    MoWatch names={0};
    int rc=mo_filter(c,list,&names);JS_FreeValue(c,list);
    if(rc<0)return -1;
    spec->count=names.filters;
    for(int j=0;j<spec->count;j++)strcpy(spec->observed[j],names.names[j]);
    return 0;
}
static JSValue ce_when(JSContext *c,const char *name,int valid,int type){
    int slot=-1;
    for(int k=0;k<CE_AWAIT;k++){
        if(*ce_wait[k].name&&!strcmp(name,ce_wait[k].name))return JS_DupValue(c,ce_wait[k].promise);
        if(!*ce_wait[k].name&&slot<0)slot=k;
    }
    if(slot<0&&valid&&type<0)return JS_ThrowRangeError(c,"Too many pending definitions");
    JSValue f[2],promise=JS_NewPromiseCapability(c,f);
    if(JS_IsException(promise))return promise;
    if(!valid||type>=0){
        JSValue arg=valid?JS_DupValue(c,ce_types[type].ctor):exception_value(c,"SyntaxError","Invalid custom element name");
        JSValue result=JS_IsException(arg)?JS_EXCEPTION:JS_Call(c,f[!valid],JS_UNDEFINED,1,&arg);
        JS_FreeValue(c,arg);JS_FreeValue(c,f[0]);JS_FreeValue(c,f[1]);
        if(JS_IsException(result)){JS_FreeValue(c,promise);return JS_EXCEPTION;}
        JS_FreeValue(c,result);
    }else{
        CeAwait *w=ce_wait+slot;strcpy(w->name,name);
        w->promise=JS_DupValue(c,promise);w->resolve=f[0];JS_FreeValue(c,f[1]);
    }
    return promise;
}
static int ce_resolve(JSContext *c,int type){
    for(int j=0;j<CE_AWAIT;j++){
        CeAwait *w=ce_wait+j;
        if(!*w->name||strcmp(w->name,ce_types[type].name))continue;
        JSValue fn=w->resolve;
        w->name[0]=0;JS_FreeValue(c,w->promise);
        JSValue r=JS_Call(c,fn,JS_UNDEFINED,1,&ce_types[type].ctor);
        int failed=JS_IsException(r);JS_FreeValue(c,fn);JS_FreeValue(c,r);return failed?-1:0;
    }
    return 0;
}
static JSValue ce_registry_method(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    if(!identical(self,ce_registry))return JS_ThrowTypeError(c,"Not a CustomElementRegistry");
    if(argc<(op?1:2))return JS_ThrowTypeError(c,"Missing registry argument");
    if(op==4){
        int root=node_id(args[0]);
        if(root<0&&!identical(args[0],ev_doc))return JS_ThrowTypeError(c,"Expected an upgrade root");
        int begin=ce_queued;
        return ce_result(c,begin,ce_scan(c,root,CE_ACTIVATE,-1)<0?JS_EXCEPTION:JS_UNDEFINED);
    }
    if(op==3){
        if(!JS_IsFunction(c,args[0]))return JS_ThrowTypeError(c,"Expected constructor");
        int index=ce_identify(args[0]);
        return index<0?JS_NULL:JS_NewString(c,ce_types[index].name);
    }
    char name[64]={0};size_t len=0;
    const char *s=JS_ToCStringLen(c,&len,args[0]);
    if(!s)return JS_EXCEPTION;
    int fits=len<sizeof name&&!memchr(s,0,len);
    if(fits)memcpy(name,s,len+1);
    JS_FreeCString(c,s);
    int found=ce_find(name),valid=fits&&custom_name(name);
    if(op==1)return found<0?JS_UNDEFINED:JS_DupValue(c,ce_types[found].ctor);
    if(op==2)return ce_when(c,name,valid,found);
    if(!JS_IsConstructor(c,args[1]))return JS_ThrowTypeError(c,"Expected a constructible function");
    if(!valid)return throw_dom(c,"SyntaxError","Invalid custom element name");
    if(argc>2&&!JS_IsUndefined(args[2])&&!JS_IsNull(args[2])){
        if(!JS_IsObject(args[2]))return JS_ThrowTypeError(c,"Expected ElementDefinitionOptions");
        JSValue extends=JS_GetPropertyStr(c,args[2],"extends");
        if(JS_IsException(extends))return JS_EXCEPTION;
        int custom=!JS_IsUndefined(extends);JS_FreeValue(c,extends);
        if(custom)return throw_dom(c,"NotSupportedError","Customized built-ins are unavailable");
    }
    if(ce_in_define||ce_find(name)>=0||ce_identify(args[1])>=0)
        return throw_dom(c,"NotSupportedError","Duplicate or nested definition");
    if(ce_size>=CE_LIMIT)return JS_ThrowRangeError(c,"Custom element registry full");
    CeType *spec=ce_types+ce_size;
    *spec=(CeType){.ctor=JS_DupValue(c,args[1])};strcpy(spec->name,name);
    ce_in_define=1;int rc=ce_callbacks_read(c,spec);ce_in_define=0;
    if(rc<0){ce_release(c,spec);return JS_EXCEPTION;}
    int type=ce_size++,begin=ce_queued;
    if(ce_scan(c,-1,CE_ACTIVATE,type)<0||ce_resolve(c,type)<0)return ce_result(c,begin,JS_EXCEPTION);
    return ce_result(c,begin,JS_UNDEFINED);
}
static JSValue new_character(JSContext *,JSValueConst,int,JSValueConst *,int);
static int ce_interface(JSContext *c,JSValue global,JSAtom tag,const char *name,JSValue *proto,
                        JSValueConst parent,int constructible){
    *proto=JS_NewObjectProto(c,parent);if(JS_IsException(*proto))return -1;
    int character=!strcmp(name,"Text")?3:!strcmp(name,"Comment")?8:0;
    JSValue ctor=JS_NewCFunctionMagic(c,character?new_character:ce_html_ctor,name,0,
        JS_CFUNC_constructor_magic,character?character:constructible);
    if(JS_IsException(ctor))return -1;
    if(JS_DefinePropertyValue(c,*proto,tag,JS_NewString(c,name),JS_PROP_CONFIGURABLE)<0||
       JS_SetConstructor(c,ctor,*proto)<0){JS_FreeValue(c,ctor);return -1;}
    if(constructible)ce_intrinsic=JS_DupValue(c,ctor);
    if(JS_IsObject(parent)&&strcmp(name,"CustomElementRegistry")){
        JSValue base=JS_GetPropertyStr(c,parent,"constructor");
        if(JS_IsFunction(c,base)&&JS_SetPrototype(c,ctor,base)<0){
            JS_FreeValue(c,ctor);JS_FreeValue(c,base);return -1;
        }
        JS_FreeValue(c,base);
    }
    return JS_SetPropertyStr(c,global,name,ctor)<0?-1:0;
}
static int ce_begin(JSContext *c,JSValue global){
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    JSValue object=JS_GetPropertyStr(c,global,"Object"),root=JS_GetPropertyStr(c,object,"prototype");
    JS_FreeValue(c,object);
    int err=ce_interface(c,global,key,"Node",&ce_node,proto_target,0)||
        ce_interface(c,global,key,"Element",&ce_element,ce_node,0)||
        ce_interface(c,global,key,"Attr",&ce_attr,ce_node,0)||
        ce_interface(c,global,key,"NamedNodeMap",&named_proto,root,0)||
        ce_interface(c,global,key,"HTMLElement",&ce_html,ce_element,1)||
        ce_interface(c,global,key,"HTMLUnknownElement",&ce_unknown,ce_html,0)||
        ce_interface(c,global,key,"HTMLTemplateElement",&ce_template,ce_html,0)||
        ce_interface(c,global,key,"HTMLSlotElement",&ce_slot,ce_html,0)||
        ce_interface(c,global,key,"DocumentType",&ce_doctype,ce_node,0)||
        ce_interface(c,global,key,"CharacterData",&ce_data,ce_node,0)||
        ce_interface(c,global,key,"Text",&ce_text,ce_data,0)||
        ce_interface(c,global,key,"Comment",&ce_comment,ce_data,0)||
        ce_interface(c,global,key,"HTMLInputElement",&ce_input,ce_html,0)||
        ce_interface(c,global,key,"HTMLFormElement",&ce_form,ce_html,0)||
        ce_interface(c,global,key,"HTMLButtonElement",&ce_button,ce_html,0)||
        ce_interface(c,global,key,"HTMLDivElement",&ce_div,ce_html,0)||
        ce_interface(c,global,key,"HTMLParagraphElement",&ce_p,ce_html,0)||
        ce_interface(c,global,key,"HTMLSpanElement",&ce_span,ce_html,0)||
        ce_interface(c,global,key,"Window",&ce_window,proto_target,0)||
        ce_interface(c,global,key,"Navigator",&ce_navigator,root,0)||
        ce_interface(c,global,key,"CustomElementRegistry",&ce_registry_proto,root,0);
    for(unsigned i=0;i<LILT_HTML_COUNT&&!err;i++)
        err=ce_interface(c,global,key,html_names[i][1],ce_special+i,ce_html,0);
    if(!err)err=JS_SetPrototype(c,global,ce_window)<0||
        JS_DefinePropertyValue(c,global,key,JS_NewString(c,"Window"),JS_PROP_CONFIGURABLE)<0;
    JS_FreeValue(c,root);JS_FreeAtom(c,key);if(err)return -1;
    if(attr_node_prototype(c)<0||named_methods(c))return -1;
    ce_registry=JS_NewObjectProto(c,ce_registry_proto);
    const char *ops[]={"define","get","whenDefined","getName","upgrade"};
    for(int i=0;i<5;i++)method(c,ce_registry_proto,ops[i],ce_registry_method,i?1:2,i);
    const char *types[]={"ELEMENT_NODE","ATTRIBUTE_NODE","TEXT_NODE","CDATA_SECTION_NODE",
        "ENTITY_REFERENCE_NODE","ENTITY_NODE","PROCESSING_INSTRUCTION_NODE","COMMENT_NODE",
        "DOCUMENT_NODE","DOCUMENT_TYPE_NODE","DOCUMENT_FRAGMENT_NODE","NOTATION_NODE"};
    JSValue ctor=JS_GetPropertyStr(c,global,"Node");
    for(int i=0;i<12;i++){
        JS_DefinePropertyValueStr(c,ctor,types[i],JS_NewInt32(c,i+1),JS_PROP_ENUMERABLE);
        JS_DefinePropertyValueStr(c,ce_node,types[i],JS_NewInt32(c,i+1),JS_PROP_ENUMERABLE);
    }
    JS_FreeValue(c,ctor);
    return JS_DefinePropertyValueStr(c,global,"customElements",JS_DupValue(c,ce_registry),JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE)<0?-1:0;
}
static void ce_end(JSContext *c){
    if(ce_pending)for(unsigned i=0;i<page.count;i++)ce_clear(c,(int)i);
    named_finish(c);attr_nodes_finish(c);
    for(int i=0;i<ce_size;i++)ce_release(c,ce_types+i);
    for(int i=0;i<CE_AWAIT;i++)if(*ce_wait[i].name){
        JS_FreeValue(c,ce_wait[i].promise);JS_FreeValue(c,ce_wait[i].resolve);
    }
    for(unsigned i=0;i<LILT_HTML_COUNT;i++)JS_FreeValue(c,ce_special[i]);
    JSValue values[]={ce_registry,ce_registry_proto,ce_node,ce_element,ce_html,ce_unknown,ce_window,ce_navigator,
        ce_data,ce_text,ce_comment,ce_attr,ce_intrinsic,ce_template,ce_doctype,ce_slot,ce_div,ce_p,ce_span,ce_input,ce_form,ce_button};
    for(unsigned i=0;i<sizeof values/sizeof values[0];i++)JS_FreeValue(c,values[i]);
}
#endif
