#ifndef LILT_DOM_TREE_H
#define LILT_DOM_TREE_H
/* Detached subdocuments and fragments live only in the isolated worker.
 * Never export a cloned document, a processing instruction, a comment or a
 * detached worker-only node into the host. No external resource loads. */
static JSValue doc_proto,html_doc_proto,fragment_proto,implementation;
static int owner[NODES];
static unsigned char html_doc_kind[NODES];
static int html_document(JSContext *c,int id){
    html_doc_kind[id]=1;return JS_SetPrototype(c,elements[id],html_doc_proto);
}
static int ce_interface(JSContext *,JSValue,JSAtom,const char *,JSValue *,JSValueConst,int);
static int node_prototypes(JSContext *);
/* A fragment is not an ordinary child of its template, but it participates
 * in host-including hierarchy checks. Zero means no host. */
static unsigned template_host[NODES],template_fragment[NODES],template_document[NODES+1];
static int is_host_ancestor(int node,int possible){
    for(unsigned depth=0;depth<=page.count;depth++){
        if(node==possible)return 1;
        if(template_host[node])node=(int)template_host[node]-1;
        else{
            unsigned up=shadow_parent(node);
            if(up>=page.count)return 0;
            node=(int)up;
        }
    }
    return 1;
}
static int init_node(JSContext *c,unsigned i);
static JSValue clone_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode);
static int node_kind(const char *name){
    if(*name!='#')return 1;
    if(!strcmp(name,"#text"))return 3;
    if(!strcmp(name,"#processing-instruction"))return 7;
    if(!strcmp(name,"#comment"))return 8;
    if(!strcmp(name,"#document"))return 9;
    if(!strcmp(name,"#doctype"))return 10;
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
        uint32_t p=shadow_parent(i);
        if(p==ORIGINAL_ROOT)return -1;
        if(p>=page.count)return owner[i];
        i=(int)p;
    }
    return -1;
}
#include "dom_edit.h"
static int make_node(JSContext *c,const char *name,const char *data,int doc){
    if(page.count>=WIRE_NODES+parser_script_count||strlen(name)>=64||strlen(data)>=TEXT){
        JS_ThrowRangeError(c,"Node limit reached");return -1;
    }
    unsigned i=page.count++;JNode *n=page.nodes+i;
    memset(n,0,sizeof *n);strcpy(n->name,name);strcpy(n->text,data);
    owner[i]=doc;n->order=++serial;n->index=ORIGINAL_ROOT;n->parent=DETACHED;
    if(init_node(c,i)<0)return -1;
    return (int)i;
}
#include "dom_template.h"
static int clone_branch(JSContext *c,int src,int deep,int doc,unsigned end,unsigned depth){
    if(depth>64){JS_ThrowRangeError(c,"Clone depth limit");return -1;}
    JNode *source=page.nodes+src;
    const char *text=deep||is_data_node(src)?source->text:"";
    int copy=make_node(c,source->name,text,doc);if(copy<0)return -1;
    if(node_kind(source->name)==10){
        if(copy_doctype(c,src,copy)<0)return -1;
    }
    attr_maps[copy]=attr_maps[src];
    const char *style=attr_value((unsigned)copy,"style");
    if(style&&decl_refresh(c,(unsigned)copy,style))return -1;
    script_force_async[copy]=script_force_async[src];
#ifdef LILT_TEST_NETWORK
    dynamic_copy((unsigned)copy,(unsigned)src);
#endif
    if(node_kind(source->name)==7){
        JSValue target=JS_GetPropertyStr(c,elements[src],"target");
        if(JS_IsException(target)||JS_SetPropertyStr(c,elements[copy],"target",target)<0)return -1;
    }
    int shadow=shadow_root_id(src);
    if(shadow>=0&&shadow_states[shadow].clonable){
        int duplicate=shadow_make(c,copy,shadow_states[shadow]);
        if(duplicate<0)return -1;
        {
            int child;unsigned passed=0;
            while((child=child_after(shadow,passed,end,0))>=0){
                passed=page.nodes[child].order;
                int item=clone_branch(c,child,1,doc,end,depth+1);
                if(item<0||attach_one(c,duplicate,item))return -1;
            }
        }
    }
    if(deep){
        if(template_fragment[src]){
            int from=(int)template_fragment[src]-1,to=template_get(c,copy);
            if(to<0)return -1;
            int nested_doc=owner_of(to);
            int child;unsigned passed=0;
            while((child=child_after((unsigned)from,passed,end,0))>=0){
                passed=page.nodes[child].order;
                int item=clone_branch(c,child,1,nested_doc,end,depth+1);
                if(item<0||attach_one(c,to,item))return -1;
            }
        }
        unsigned at=0;int kid;
        while((kid=child_after((unsigned)src,at,end,0))>=0){
            at=page.nodes[kid].order;
            if(packed_leaf[kid])continue;
            int duplicate=clone_branch(c,kid,1,doc,end,depth+1);
            if(duplicate<0||attach_one(c,copy,duplicate)<0)return -1;
        }
    }
    return copy;
}
static JSValue clone_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    int doc=node_id(self),copy=-1;
    if(mode&&(!argc||!(identical(self,ev_doc)||(doc>=0&&node_kind(page.nodes[doc].name)==9))))
        return JS_ThrowTypeError(c,"Expected document and node");
    JSValueConst source=mode?argv[0]:self;
    int id=node_id(source);
    if(id>=0&&shadow_is_root(id))return throw_dom(c,"NotSupportedError","Cannot copy ShadowRoot directly");
    int deep=argc>mode?JS_ToBool(c,argv[mode]):0;
    unsigned end=page.count;
    if(mode){
        AttrHandle *h=attr_receiver(source);
        if(h)return attr_alloc(c,-1,doc,&h->data);
    }
    if(id<0&&!identical(source,ev_doc))return JS_ThrowTypeError(c,"Not a Node");
    if(id<0||node_kind(page.nodes[id].name)==9){
        if(mode)return throw_dom(c,"NotSupportedError","Cannot import a document");
        copy=make_node(c,"#document","",-1);if(copy<0)return JS_EXCEPTION;
        if((id<0||html_doc_kind[id])&&html_document(c,copy)<0)return JS_EXCEPTION;
        if(deep){
            int root=child_after(id<0?ORIGINAL_ROOT:(unsigned)id,0,end,1);
            if(root>=0){
                int node=clone_branch(c,root,1,copy,end,0);
                if(node<0||attach_one(c,copy,node)<0)return JS_EXCEPTION;
            }
        }
    }else copy=clone_branch(c,id,deep,mode?doc:owner_of(id),end,0);
    if(copy<0||shadow_sync(c)<0)return JS_EXCEPTION;
    if(ce_size&&owner_of(copy)<0){
        int begin=ce_queued;
        if(ce_scan(c,copy,CE_ACTIVATE,-1)<0||ce_flush(c,begin)<0)return JS_EXCEPTION;
    }
    return JS_DupValue(c,elements[copy]);
}
static JSValue doc_child(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    int id=node_id(self);
    if(!identical(self,ev_doc)&&(id<0||node_kind(page.nodes[id].name)!=9))
        return JS_ThrowTypeError(c,"Expected a Document");
    if(mode==3){
        unsigned p=id<0?ORIGINAL_ROOT:(unsigned)id;
        for(unsigned j=0;j<page.count;j++)
            if(page.nodes[j].parent==p&&node_kind(page.nodes[j].name)==10)return JS_DupValue(c,elements[j]);
        return JS_NULL;
    }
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
        if(html_document(c,id)<0)return JS_EXCEPTION;
        int type=doctype_new(c,id,"html","","");
        if(type<0||attach_one(c,id,type))return JS_EXCEPTION;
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
    JSValue api=JS_NewObjectProto(c,implementation);
    JSValue index=JS_NewInt32(c,live?-1:node_id(o));
    JS_SetPropertyStr(c,api,"createDocumentType",JS_NewCFunctionData(c,doctype_create,3,0,1,&index));
    JS_SetPropertyStr(c,o,"implementation",api);
    JS_SetPropertyStr(c,o,"defaultView",live?JS_DupValue(c,ev_global):JS_NULL);
    if(!live)setstr(c,o,"title","");
}
/* One function per interface rather than dozens of duplicate per-node
 * functions. Validate the receiving Document before calling creation APIs. */
static JSValue document_factory(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    int id=node_id(self);
    if(!identical(self,ev_doc)&&(id<0||node_kind(page.nodes[id].name)!=9))
        return JS_ThrowTypeError(c,"Expected a Document");
    if(mode==0||mode==1)return create_element(c,self,argc,argv,mode);
    if(mode==2||mode==3)return attr_node_create(c,self,argc,argv,mode-2);
    return make_special(c,self,argc,argv,mode);
}
static void document_prototype(JSContext *c,JSValue o){
    selectors(c,o,1);
    method(c,o,"importNode",clone_js,1,1);
    method(c,o,"createElement",document_factory,1,0);method(c,o,"createTextNode",document_factory,1,1);
    method(c,o,"createEvent",create_event,1,0);
    method(c,o,"createTreeWalker",walk_create,1,0);method(c,o,"createNodeIterator",walk_create,1,1);
    method(c,o,"createAttribute",document_factory,1,2);method(c,o,"createAttributeNS",document_factory,2,3);
    method(c,o,"createDocumentFragment",document_factory,0,11);method(c,o,"createComment",document_factory,1,8);
    method(c,o,"createProcessingInstruction",document_factory,2,7);
    const char *keys[]={"documentElement","head","body","doctype"};
    for(int k=0;k<4;k++){
        JSAtom atom=JS_NewAtom(c,keys[k]);
        JS_DefinePropertyGetSet(c,o,atom,JS_NewCFunctionMagic(c,doc_child,keys[k],0,JS_CFUNC_generic_magic,k),
            JS_UNDEFINED,JS_PROP_ENUMERABLE);JS_FreeAtom(c,atom);
    }
}
static int tree_start(JSContext *c,JSValue global,JSValue doc){
    for(int i=0;i<NODES;i++)owner[i]=-1;
    doc_proto=JS_NewObjectProto(c,ce_node);fragment_proto=JS_NewObjectProto(c,ce_node);
    implementation=JS_NewObject(c);method(c,implementation,"createHTMLDocument",make_doc,0,1);
    JSValue ctor=JS_NewCFunctionMagic(c,make_doc,"Document",0,JS_CFUNC_constructor_magic,0);
    if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,doc_proto)<0){JS_FreeValue(c,ctor);return -1;}
    JSValue base=JS_GetPropertyStr(c,global,"Node");
    if(JS_SetPrototype(c,ctor,base)<0){JS_FreeValue(c,base);JS_FreeValue(c,ctor);return -1;}
    JS_SetPropertyStr(c,global,"Document",ctor);
    JSValue symbol=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,symbol,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,symbol);
    int bad=ce_interface(c,global,key,"HTMLDocument",&html_doc_proto,doc_proto,0);
    JS_FreeAtom(c,key);
    if(bad){JS_FreeValue(c,base);return -1;}
    ctor=JS_NewCFunctionMagic(c,make_special,"DocumentFragment",0,JS_CFUNC_constructor_magic,11);
    if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,fragment_proto)<0||JS_SetPrototype(c,ctor,base)<0){
        JS_FreeValue(c,base);JS_FreeValue(c,ctor);return -1;
    }
    JS_FreeValue(c,base);
    JS_SetPropertyStr(c,global,"DocumentFragment",ctor);
    if(walks_begin(c,global)||template_interfaces(c,global))return -1;
    document_prototype(c,doc_proto);selectors(c,fragment_proto,1);selectors(c,ce_element,0);
    if(node_prototypes(c)||JS_SetPrototype(c,doc,html_doc_proto)<0)return -1;
    document_hooks(c,doc,1);return 0;
}
static void tree_finish(JSContext *c){
    walks_end(c);
    JS_FreeValue(c,html_doc_proto);JS_FreeValue(c,doc_proto);JS_FreeValue(c,fragment_proto);JS_FreeValue(c,implementation);
}
static int display_node(unsigned i){
    int kind=node_kind(page.nodes[i].name);
    if(packed_leaf[i]||(kind!=1&&kind!=3)||!connected(i))return 0;
    /* Runtime script and meta nodes stay queryable in the realm. Neither
     * belongs on the render wire: a new meta element cannot reinterpret
     * already-frozen response policy, encoding or navigation in the host. */
    if(shadow_count&&!strcmp(page.nodes[i].name,"style")&&shadow_is_root(shadow_tree_root((int)i)))return 0;
    unsigned n=i;
    for(unsigned depth=0;n<page.count&&depth<page.count;depth++,n=shadow_paint_parent(n))
        if(!strcmp(page.nodes[n].name,"script")||!strcmp(page.nodes[n].name,"meta"))return 0;
    return n==ORIGINAL_ROOT;
}
static void compact_output(unsigned original){
    /* Mutable worker-only indices must never alias a host node. Original
     * identities stay fixed; new visible descendants are packed in order. */
    unsigned indices[NODES],parents[NODES],orders[NODES],used=0;
    for(unsigned i=0;i<page.count;i++){
        int visible=display_node(i);
        indices[i]=(i<original||visible)?used++:DETACHED;
        parents[i]=shadow_count&&!visible?DETACHED:shadow_paint_parent(i);orders[i]=shadow_paint_order(i);
    }
    if(page.clip.bytes)page.clip.node=indices[page.clip.node];
    if(page.audio.bytes)page.audio.node=indices[page.audio.node];
    for(unsigned i=0;i<page.count;i++)if(indices[i]!=DETACHED){
        JNode *n=page.nodes+i;
        n->parent=parents[i];n->order=orders[i];
        if(slot_first[i])n->text[0]=0;
        if(n->parent<page.count)n->parent=indices[n->parent];
        if(indices[i]!=i)page.nodes[indices[i]]=*n;
    }
    memset(page.nodes+used,0,sizeof(JNode)*(page.count-used));page.count=used;
}
#endif
