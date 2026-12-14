#ifndef LILT_DOM_TREE_H
#define LILT_DOM_TREE_H
/* Detached subdocuments and fragments live only in the isolated worker.
 * Never export a cloned document, a processing instruction, a comment or a
 * detached worker-only node into the host. No external resource loads. */
static JSValue doc_proto,fragment_proto,implementation;
static int owner[NODES];
static int init_node(JSContext *c,unsigned i);
static JSValue clone_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode);
static int node_kind(const char *name){
    if(*name!='#')return 1;
    if(!strcmp(name,"#text"))return 3;
    if(!strcmp(name,"#processing-instruction"))return 7;
    if(!strcmp(name,"#comment"))return 8;
    if(!strcmp(name,"#document"))return 9;
    return 11;
}
static int child_after(unsigned parent,unsigned order,unsigned end,int elements_only){
    int best=-1;
    for(unsigned i=0;i<end;i++){
        JNode *n=&page.nodes[i];
        if(n->parent!=parent||n->order<=order||(elements_only&&*n->name=='#'))continue;
        if(best<0||n->order<page.nodes[best].order)best=(int)i;
    }
    return best;
}
static int owner_of(int i){
    if(i<0)return -1;
    for(unsigned k=0;k<page.count;k++){
        if(node_kind(page.nodes[i].name)==9)return i;
        uint32_t p=page.nodes[i].parent;
        if(p==ORIGINAL_ROOT)return -1;
        if(p>=page.count)return owner[i];
        i=(int)p;
    }
    return -1;
}
static int attach_one(JSContext *c,int id,int kid){
    int kind=node_kind(page.nodes[kid].name);
    if(kind==9||kid==id||descendant((unsigned)id,(unsigned)kid)){
        throw_dom(c,"HierarchyRequestError","Invalid document hierarchy");return -1;
    }
    if(serial>=100000){JS_ThrowRangeError(c,"Too many mutations");return -1;}
    if(kind==11){
        int j;
        while((j=child_after((unsigned)kid,0,page.count,0))>=0)
            if(attach_one(c,id,j)<0)return -1;
        return 0;
    }
    int parent_kind=node_kind(page.nodes[id].name);
    if((parent_kind!=1&&parent_kind!=11&&parent_kind!=9)||
       (parent_kind==9&&(kind==3||(kind==1&&child_after(id,0,page.count,1)>=0)))){
        throw_dom(c,"HierarchyRequestError","Invalid parent node");return -1;
    }
    owner[kid]=owner_of(id);page.nodes[kid].parent=(unsigned)id;page.nodes[kid].order=++serial;
#ifdef LILT_TEST_NETWORK
    dynamic_attach((unsigned)kid);
#endif
    return 0;
}
static int make_node(JSContext *c,const char *name,const char *data,int doc){
    if(page.count>=NODES||strlen(name)>=64||strlen(data)>=TEXT){
        JS_ThrowRangeError(c,"Node limit reached");return -1;
    }
    unsigned i=page.count++;JNode *n=page.nodes+i;
    memset(n,0,sizeof *n);strcpy(n->name,name);strcpy(n->text,data);
    owner[i]=doc;n->order=++serial;n->index=ORIGINAL_ROOT;n->parent=DETACHED;
    if(init_node(c,i)<0)return -1;
    return (int)i;
}
static int clone_branch(JSContext *c,int src,int deep,int doc,unsigned end,unsigned depth){
    if(depth>64){JS_ThrowRangeError(c,"Clone depth limit");return -1;}
    JNode *source=page.nodes+src;
    char text[TEXT]={0};
    if(property(c,elements[src],"textContent",text,sizeof text)<0){JS_ThrowRangeError(c,"Clone text limit");return -1;}
    int copy=make_node(c,source->name,text,doc);if(copy<0)return -1;
    attr_maps[copy]=attr_maps[src];
#ifdef LILT_TEST_NETWORK
    dynamic_copy((unsigned)copy,(unsigned)src);
#endif
    if(node_kind(source->name)==7){
        JSValue target=JS_GetPropertyStr(c,elements[src],"target");
        if(JS_IsException(target)||JS_SetPropertyStr(c,elements[copy],"target",target)<0)return -1;
    }
    if(deep){
        unsigned at=0;int kid;
        while((kid=child_after((unsigned)src,at,end,0))>=0){
            at=page.nodes[kid].order;
            int duplicate=clone_branch(c,kid,1,doc,end,depth+1);
            if(duplicate<0||attach_one(c,copy,duplicate)<0)return -1;
        }
    }
    return copy;
}
static JSValue clone_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)mode;
    int id=node_id(self),deep=argc?JS_ToBool(c,argv[0]):0,copy=-1;
    unsigned end=page.count;
    if(id<0&&!identical(self,ev_doc))return JS_ThrowTypeError(c,"Not a Node");
    if(id<0||node_kind(page.nodes[id].name)==9){
        copy=make_node(c,"#document","",-1);if(copy<0)return JS_EXCEPTION;
        if(deep){
            int root=child_after(id<0?ORIGINAL_ROOT:(unsigned)id,0,end,1);
            if(root>=0){
                int node=clone_branch(c,root,1,copy,end,0);
                if(node<0||attach_one(c,copy,node)<0)return JS_EXCEPTION;
            }
        }
    }else copy=clone_branch(c,id,deep,owner_of(id),end,0);
    return copy<0?JS_EXCEPTION:JS_DupValue(c,elements[copy]);
}
static JSValue doc_child(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    int id=node_id(self);
    int root=child_after(id<0?ORIGINAL_ROOT:(unsigned)id,0,page.count,1);
    if(root<0)return JS_NULL;
    if(!mode)return JS_DupValue(c,elements[root]);
    unsigned at=0;int kid;
    while((kid=child_after((unsigned)root,at,page.count,1))>=0){
        at=page.nodes[kid].order;
        if(!strcmp(page.nodes[kid].name,mode==1?"head":"body"))return JS_DupValue(c,elements[kid]);
    }
    return JS_NULL;
}
static JSValue make_special(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    int doc=node_id(self);
    char data[TEXT]={0},target[64]={0};
    if(mode==7||mode==8){
        int k=mode==7;
        if(argc<=k)return JS_ThrowTypeError(c,"Missing character data");
        if(!attr_copy(c,data,sizeof data,argv[k]))return JS_EXCEPTION;
        if(mode==7){
            if(!attr_copy(c,target,sizeof target,argv[0]))return JS_EXCEPTION;
            if(!valid_name(target)||strstr(data,"?>"))return throw_dom(c,"InvalidCharacterError","Invalid processing instruction");
        }
    }
    int i=make_node(c,mode==7?"#processing-instruction":mode==8?"#comment":"#document-fragment",data,doc);
    if(i<0)return JS_EXCEPTION;
    if(mode==7){setstr(c,elements[i],"target",target);setstr(c,elements[i],"nodeName",target);}
    return JS_DupValue(c,elements[i]);
}
static JSValue make_doc(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;
    int id=make_node(c,"#document","",-1);if(id<0)return JS_EXCEPTION;
    if(mode){
        int html=make_node(c,"html","",id),head=make_node(c,"head","",id),body=make_node(c,"body","",id);
        if(html<0||head<0||body<0||attach_one(c,id,html)||attach_one(c,html,head)||attach_one(c,html,body))return JS_EXCEPTION;
        if(argc){
            char title[TITLE];if(!attr_copy(c,title,sizeof title,argv[0]))return JS_EXCEPTION;
            int t=make_node(c,"title",title,id);if(t<0||attach_one(c,head,t))return JS_EXCEPTION;
            setstr(c,elements[id],"title",title);
        }
    }
    return JS_DupValue(c,elements[id]);
}
static void document_hooks(JSContext *c,JSValue o,int live){
    JS_SetPropertyStr(c,o,"nodeType",JS_NewInt32(c,9));setstr(c,o,"nodeName","#document");
    JS_SetPropertyStr(c,o,"ownerDocument",JS_NULL);
    JS_SetPropertyStr(c,o,"implementation",JS_DupValue(c,implementation));
    JS_SetPropertyStr(c,o,"defaultView",live?JS_DupValue(c,ev_global):JS_NULL);
    if(!live)setstr(c,o,"title","");
    selectors(c,o,1);
    method(c,o,"cloneNode",clone_js,0,0);
    method(c,o,"createElement",create_element,1,0);method(c,o,"createTextNode",create_element,1,1);
    method(c,o,"createEvent",create_event,1,0);
    method(c,o,"createDocumentFragment",make_special,0,11);method(c,o,"createComment",make_special,1,8);
    method(c,o,"createProcessingInstruction",make_special,2,7);
    const char *keys[]={"documentElement","head","body"};
    for(int k=0;k<3;k++){
        JSAtom atom=JS_NewAtom(c,keys[k]);
        JS_DefinePropertyGetSet(c,o,atom,JS_NewCFunctionMagic(c,doc_child,keys[k],0,JS_CFUNC_generic_magic,k),
            JS_UNDEFINED,JS_PROP_ENUMERABLE);JS_FreeAtom(c,atom);
    }
}
static int tree_start(JSContext *c,JSValue global,JSValue doc){
    for(int i=0;i<NODES;i++)owner[i]=-1;
    doc_proto=JS_NewObjectProto(c,proto_target);fragment_proto=JS_NewObjectProto(c,proto_target);
    implementation=JS_NewObject(c);method(c,implementation,"createHTMLDocument",make_doc,0,1);
    JSValue ctor=JS_NewCFunctionMagic(c,make_doc,"Document",0,JS_CFUNC_constructor_magic,0);
    if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,doc_proto)<0){JS_FreeValue(c,ctor);return -1;}
    JS_SetPropertyStr(c,global,"Document",ctor);
    ctor=JS_NewCFunctionMagic(c,make_special,"DocumentFragment",0,JS_CFUNC_constructor_magic,11);
    if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,fragment_proto)<0){JS_FreeValue(c,ctor);return -1;}
    JS_SetPropertyStr(c,global,"DocumentFragment",ctor);
    JS_SetPrototype(c,doc,doc_proto);document_hooks(c,doc,1);return 0;
}
static void tree_finish(JSContext *c){
    JS_FreeValue(c,doc_proto);JS_FreeValue(c,fragment_proto);JS_FreeValue(c,implementation);
}
static int display_node(unsigned i){
    int kind=node_kind(page.nodes[i].name);
    if((kind!=1&&kind!=3)||!connected(i))return 0;
#ifdef LILT_TEST_NETWORK
    /* Runtime script nodes are private to the worker. Their text and source
     * metadata are neither rendered nor interpreted by the parent. */
    for(unsigned n=i;n<page.count;n=page.nodes[n].parent)
        if(!strcmp(page.nodes[n].name,"script"))return 0;
#endif
    return 1;
}
static void compact_output(unsigned original){
    /* Mutable worker-only indices must never alias a host node. Original
     * identities stay fixed; new visible descendants are packed in order. */
    unsigned indices[NODES],used=0;
    for(unsigned i=0;i<page.count;i++){
        indices[i]=(i<original||display_node(i))?used++:DETACHED;
    }
    if(page.clip.bytes)page.clip.node=indices[page.clip.node];
    if(page.audio.bytes)page.audio.node=indices[page.audio.node];
    for(unsigned i=0;i<page.count;i++)if(indices[i]!=DETACHED){
        JNode *n=page.nodes+i;
        if(n->parent<page.count)n->parent=indices[n->parent];
        if(indices[i]!=i)page.nodes[indices[i]]=*n;
    }
    memset(page.nodes+used,0,sizeof(JNode)*(page.count-used));page.count=used;
}
#endif
