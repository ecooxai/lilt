#ifndef LILT_SCRIPT_ELEMENT_H
#define LILT_SCRIPT_ELEMENT_H
/* The DOM projection never acts as a source catalog. It represents parser
 * programs already admitted by the host. No URI read here performs I/O.
 * Module preload hints are resources, not script elements. */
static int script_node[SCRIPT_LIMIT],dynamic_current=-1;
static JSValue script_list;
static unsigned script_indices;
static JSValue current_script(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    (void)argc;(void)argv;(void)op;
    if(!vm_same_object(self,ev_doc))return JS_ThrowTypeError(c,"Expected the document");
    return dynamic_current<0?JS_NULL:JS_DupValue(c,elements[dynamic_current]);
}
static JSValue script_property(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    static const char *fields[]={"src","type","integrity","crossorigin","nomodule","async","defer","text"};
    int id=node_id(self),key=op%100;
    if(id<0||strcmp(page.nodes[id].name,"script")||key<0||key>7)
        return JS_ThrowTypeError(c,"Expected a script");
    const char *name=fields[key];
    if(op<100){
        if(key==7)return JS_GetPropertyStr(c,self,"textContent");
        const char *value=attr_value((unsigned)id,name);
        if(key>=4)return JS_NewBool(c,value!=NULL||(key==5&&script_force_async[id]));
        if(key==3&&!value)return JS_NULL;
        if(!key&&value){
            g_autofree char *url=resolve_url(page.address,value);
            if(url)return JS_NewString(c,url);
        }
        return JS_NewString(c,value?value:"");
    }
    if(!argc)return JS_ThrowTypeError(c,"Missing script attribute");
    if(key==7)return JS_SetPropertyStr(c,self,"textContent",JS_DupValue(c,argv[0]))<0?JS_EXCEPTION:JS_UNDEFINED;
    size_t len=0;const char *text=NULL;
    if(key<4&&!(key==3&&JS_IsNull(argv[0]))){
        text=JS_ToCStringLen(c,&len,argv[0]);if(!text)return JS_EXCEPTION;
        if(memchr(text,0,len)){
            JS_FreeCString(c,text);return JS_ThrowTypeError(c,"Invalid script attribute");
        }
    }
    if(key==5)script_force_async[id]=0;
    const char *value=key>=4?(JS_ToBool(c,argv[0])?"":NULL):text;
    int result=write_attr(c,(unsigned)id,attr_lookup((unsigned)id,"",name),"",name,value);
    JS_FreeCString(c,text);return result?JS_EXCEPTION:JS_UNDEFINED;
}
/* Return current membership, not a snapshot. Keep only one wrapper and one
 * indexed getter per known script in the realm. Detached, shadow and inert
 * template contents are excluded by main-document tree traversal. */
enum { SC_LENGTH=1,SC_ITEM,SC_NAMED,SC_INDEX=10 };
static JSValue script_members(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    if(!vm_same_object(self,script_list))return JS_ThrowTypeError(c,"Expected a script collection");
    uint32_t index=0;const char *name=NULL;
    if(op==SC_NAMED||op==SC_ITEM){
        if(!argc)return JS_ThrowTypeError(c,"Missing collection argument");
        if(op==SC_ITEM){if(JS_ToUint32(c,&index,args[0]))return JS_EXCEPTION;}
        else{
            size_t len=0;name=JS_ToCStringLen(c,&len,args[0]);
            if(!name)return JS_EXCEPTION;
            if(!len||memchr(name,0,len)){JS_FreeCString(c,name);return JS_NULL;}
        }
    }else if(op>=SC_INDEX)index=(uint32_t)(op-SC_INDEX);
    Selector *s=calloc(1,sizeof *s);
    if(!s||!sel_tree(s,-1)){
        free(s);JS_FreeCString(c,name);return JS_ThrowRangeError(c,"Script collection traversal limit");
    }
    unsigned count=0;int found=-1;
    for(int k=0;k<s->count;k++){
        unsigned n=s->order[k];if(strcmp(page.nodes[n].name,"script"))continue;
        if(name){
            const char *id=attr_value(n,"id"),*attr=attr_value(n,"name");
            if((id&&!strcmp(id,name))||(attr&&!strcmp(attr,name))){found=(int)n;break;}
        }else if(op!=SC_LENGTH&&count==index){found=(int)n;break;}
        count++;
    }
    free(s);JS_FreeCString(c,name);
    if(op==SC_LENGTH)return JS_NewInt32(c,(int)count);
    return found<0?(op>=SC_INDEX?JS_UNDEFINED:JS_NULL):JS_DupValue(c,elements[found]);
}
static int script_index(JSContext *c){
    char key[16];
    if(script_indices>=NODES)return -1;
    snprintf(key,sizeof key,"%u",script_indices);
    return shadow_property(c,script_list,key,script_members,SC_INDEX+(int)script_indices++,-1);
}
static int script_dom_begin(JSContext *c,JSValue global,JSValue doc){
    const char *props[]={"src","type","integrity","crossOrigin","noModule","async","defer","text"};
    JSValue proto=ce_proto_for("script");
    for(int k=0;k<8;k++)if(shadow_property(c,proto,props[k],script_property,k,100+k))return -1;
    if(shadow_property(c,doc,"currentScript",current_script,0,-1))return -1;
    JSValue symbol=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,symbol,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,symbol);
    JSValue object=JS_GetPropertyStr(c,global,"Object"),root=JS_GetPropertyStr(c,object,"prototype");
    JSValue collection=JS_UNDEFINED;
    int err=ce_interface(c,global,key,"HTMLCollection",&collection,root,0);
    JS_FreeValue(c,root);JS_FreeValue(c,object);JS_FreeAtom(c,key);
    if(err){JS_FreeValue(c,collection);return -1;}
    method(c,collection,"item",script_members,1,SC_ITEM);
    method(c,collection,"namedItem",script_members,1,SC_NAMED);
    err=shadow_property(c,collection,"length",script_members,SC_LENGTH,-1);
    script_list=JS_NewObjectProto(c,collection);JS_FreeValue(c,collection);
    return err||JS_IsException(script_list)||
        JS_DefinePropertyValueStr(c,doc,"scripts",JS_DupValue(c,script_list),JS_PROP_ENUMERABLE)<0;
}
static int script_parser_nodes(JSContext *c,unsigned original){
    for(unsigned k=0;k<page.scripts;k++){
        const ProgramInfo *s=program_info+k;script_node[k]=-1;
        if(!program_valid(s,original,k?program_info[k-1].order:0))return -1;
        if(s->kind==MODULE_PRELOAD)continue;
        if(page.count>=NODES||parser_script_count>=SCRIPT_LIMIT)return -1;
        if(s->parent<original&&page.nodes[s->parent].order>=s->order)return -1;
        unsigned i=page.count++;script_node[k]=(int)i;parser_script_count++;
        JNode *n=&page.nodes[i];memset(n,0,sizeof *n);
        n->index=ORIGINAL_ROOT;n->order=s->order;n->parent=s->parent;
        if(n->order>serial)serial=n->order;
        strcpy(n->name,"script");
        if(s->bits&PS_ID){strcpy(n->id,s->id);n->present|=1;}
        if(s->bits&PS_CLASS){strcpy(n->classes,s->classes);n->present|=2;}
        /* Avoid treating bytes obtained for an external resource as inline
         * content. Large inline sources stay outside bounded DOM strings. */
        size_t size=page.offsets[k+1]-page.offsets[k];
        if(!(s->bits&PS_SRC)&&!*s->url&&size<=TEXT)memcpy(n->text,source_bytes+page.offsets[k],size);
#ifdef LILT_TEST_NETWORK
        dynamic_inert(i);
#endif
        if(init_node(c,i))return -1;
        const char *fields[]={"src","type","integrity","crossorigin","async","defer"};
        const char *values[]={s->source,s->type,s->integrity,s->crossorigin,"",""};
        for(unsigned j=0;j<6;j++)if((s->bits&(1u<<j))&&write_attr(c,i,NULL,"",fields[j],values[j]))return -1;
    }
    return 0;
}
#endif
