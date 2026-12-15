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
static int resource_script_event(JSContext *c,JSRuntime *rt,unsigned id,int ok){
    JSValue ev=new_event(c,ok?"load":"error",0,0,0,0);
    if(JS_IsException(ev))return -1;
    EventState *state=event_state(ev);
    if(state)state->trusted=1;
    JSValue ret=dispatch(c,elements[id],ev);
    JS_FreeValue(c,ev);int fail=JS_IsException(ret);JS_FreeValue(c,ret);
    return fail||jobs(c,rt)||interrupt(rt,NULL)?-1:0;
}
static JSValue script_supports(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    (void)self;(void)op;
    if(!argc)return JS_ThrowTypeError(c,"Missing script type");
    size_t len=0;const char *v=JS_ToCStringLen(c,&len,args[0]);
    if(!v)return JS_EXCEPTION;
    int supported=(len==7&&!memcmp(v,"classic",7))||(len==6&&!memcmp(v,"module",6));
    JS_FreeCString(c,v);return JS_NewBool(c,supported);
}
static const char *script_enum(int key,const char *v){
    if(key==3)return !strcasecmp(v,"use-credentials")?"use-credentials":"anonymous";
    if(key==8)return !strcasecmp(v,"low")?"low":!strcasecmp(v,"high")?"high":"auto";
    if(key==9){
        static const char *const values[]={"no-referrer","no-referrer-when-downgrade","origin",
            "origin-when-cross-origin","same-origin","strict-origin","strict-origin-when-cross-origin","unsafe-url",NULL};
        for(int k=0;values[k];k++)if(!strcasecmp(v,values[k]))return values[k];
        return "";
    }
    return v;
}
/* HTMLScriptElement.text is child Text content, not the recursive
 * textContent of descendant elements. A packed Text child has one copy
 * on its parent until it is materialized by a tree operation. */
static JSValue script_text(JSContext *c,unsigned id){
#ifdef LILT_OFFLINE_SURFACE
    if(state_text[id]&&child_after(id,0,page.count,0)<0)return JS_NewString(c,state_text[id]);
#endif
    char *buf=js_malloc(c,65536);if(!buf)return JS_EXCEPTION;
#ifdef LILT_OFFLINE_SURFACE
    const char *base=state_text[id]?state_text[id]:page.nodes[id].text;
    size_t used=strlen(base);
    if(used>65535){js_free(c,buf);return JS_ThrowRangeError(c,"Script text too long");}
    memcpy(buf,base,used);
#else
    size_t used=strlen(page.nodes[id].text);
    memcpy(buf,page.nodes[id].text,used);
#endif
    int child;unsigned at=0;
    while((child=child_after(id,at,page.count,0))>=0){
        const JNode *n=&page.nodes[child];at=n->order;
        if(packed_leaf[child]||strcmp(n->name,"#text"))continue;
        size_t len=strlen(n->text);
        if(len>65535-used){js_free(c,buf);return JS_ThrowRangeError(c,"Script text too long");}
        memcpy(buf+used,n->text,len);used+=len;
    }
    JSValue value=JS_NewStringLen(c,buf,used);js_free(c,buf);return value;
}
#if LILT_FILE_CLASSIC
/* Restricted to the explicit file opt-in when NO CSP was supplied. This
 * path has no loader, admits no external source or module, and cannot run
 * a parser element, a clone, a fragment created from markup, or an element
 * in an inert or shadow tree. No resetting the worker time/heap limits. */
static int local_inline(JSContext *c,unsigned i){
    if(!file_created[i]||file_started[i]||!connected(i)||owner_of((int)i)>=0||shadow_tree_root((int)i)!=-1)return 0;
    if(attr_value(i,"src")||attr_value(i,"nomodule")){file_started[i]=1;return 0;}
    const char *type=attr_value(i,"type");
    if(type&&*type&&strcasecmp(type,"text/javascript")&&strcasecmp(type,"application/javascript"))return 0;
    JSValue source=script_text(c,i);if(JS_IsException(source))return -1;
    size_t bytes=0;const char *code=JS_ToCStringLen(c,&bytes,source);JS_FreeValue(c,source);
    if(!code)return -1;
    if(!bytes){JS_FreeCString(c,code);return 0;}
    file_started[i]=1;
    if(file_depth>=4||file_count>=16||page.scripts+file_count>=SCRIPT_LIMIT||
       bytes>8192||bytes>=32768-file_bytes||bytes>=PROGRAM-page.offsets[page.scripts]-file_bytes||
       memchr(code,0,bytes)){
        JS_FreeCString(c,code);JS_ThrowRangeError(c,"Local inline source budget reached");return -1;
    }
    file_count++;file_bytes+=(unsigned)bytes+1;file_depth++;
    int saved=dynamic_current;dynamic_current=(int)i;
    JSValue result=JS_Eval(c,code,bytes,page.address,JS_EVAL_TYPE_GLOBAL);
    JS_FreeCString(c,code);
    int fail=JS_IsException(result)&&report_pending(c,page.address)<0;
    JS_FreeValue(c,result);dynamic_current=saved;file_depth--;
    /* The surrounding JS execution context is still active. Its own
     * cleanup checkpoint drains promises after restoring currentScript. */
    return fail?-1:0;
}
static int local_inserted(JSContext *c,int parent,const int *added,int n){
    if(!page.local_inline||!file_created_count||parent<0||!connected((unsigned)parent))return 0;
    if(file_created[parent])return local_inline(c,(unsigned)parent);
    if(!n)return 0;
    if(n==1&&file_created[added[0]])return local_inline(c,(unsigned)added[0]);
    Selector *tree=calloc(1,sizeof *tree);
    if(!tree||!sel_tree(tree,-1)){
        free(tree);JS_ThrowRangeError(c,"Local script subtree traversal");return -1;
    }
    /* Freeze candidates before any callback can rearrange the tree. */
    int count=0;
    for(int k=0;k<tree->count;k++){
        unsigned i=tree->order[k];if(!file_created[i]||file_started[i])continue;
        for(int j=0;j<n;j++)if(i==(unsigned)added[j]||descendant(i,(unsigned)added[j])){
            tree->order[count++]=i;break;
        }
    }
    int fail=0;
    for(int k=0;k<count&&!fail;k++)fail=local_inline(c,tree->order[k]);
    free(tree);return fail;
}
#endif
static JSValue script_property(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    static const char *fields[]={"src","type","integrity","crossorigin","nomodule","async","defer","text",
                                 "fetchpriority","referrerpolicy","charset","event","for"};
    int id=node_id(self),key=op%100;
    if(id<0||strcmp(page.nodes[id].name,"script")||key<0||key>12)
        return JS_ThrowTypeError(c,"Expected a script");
    const char *name=fields[key];
    int boolean=key>=4&&key<=6;
    if(op<100){
        if(key==7)return script_text(c,(unsigned)id);
        const char *value=attr_value((unsigned)id,name);
        if(boolean)return JS_NewBool(c,value!=NULL||(key==5&&script_force_async[id]));
        if(key==3&&!value)return JS_NULL;
        if(!key&&value){
            g_autofree char *url=resolve_url(page.address,value);
            if(url)return JS_NewString(c,url);
        }
        return JS_NewString(c,script_enum(key,value?value:""));
    }
    if(!argc)return JS_ThrowTypeError(c,"Missing script attribute");
#ifdef LILT_TYPED_FIXTURE
    if(key==0||key==7)return JS_ThrowTypeError(c,"No dynamic script authority");
#endif
    if(key==7){
        JSValue as_text=JS_ToString(c,argv[0]);if(JS_IsException(as_text))return JS_EXCEPTION;
        return JS_SetPropertyStr(c,self,"textContent",as_text)<0?JS_EXCEPTION:JS_UNDEFINED;
    }
    size_t len=0;const char *text=NULL;
    if(!boolean&&!(key==3&&JS_IsNull(argv[0]))){
        text=JS_ToCStringLen(c,&len,argv[0]);if(!text)return JS_EXCEPTION;
        if(memchr(text,0,len)){
            JS_FreeCString(c,text);return JS_ThrowTypeError(c,"Invalid script attribute");
        }
    }
    if(key==5)script_force_async[id]=0;
    const char *value=boolean?(JS_ToBool(c,argv[0])?"":NULL):text;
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
    const char *props[]={"src","type","integrity","crossOrigin","noModule","async","defer","text",
                         "fetchPriority","referrerPolicy","charset","event","htmlFor"};
    JSValue ctor=JS_GetPropertyStr(c,global,"HTMLScriptElement");
    if(JS_IsException(ctor))return -1;
    method(c,ctor,"supports",script_supports,1,0);JS_FreeValue(c,ctor);
    JSValue proto=ce_proto_for("script");
    for(int k=0;k<13;k++)if(shadow_property(c,proto,props[k],script_property,k,100+k))return -1;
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
/* Future script elements are not visible in document.scripts or selectors
 * before their position in the parser queue. Other markup is still built in
 * one snapshot, rather than by a streaming tree builder. */
static int script_reveal(JSContext *c,JSValue global,unsigned k){
    int id=script_node[k];if(id<0)return 0;
    JNode *n=page.nodes+id;n->parent=program_info[k].parent;
    if(*n->id&&shadow_tree_root(id)==-1){
        JSAtom key=JS_NewAtom(c,n->id);
        int has=JS_HasProperty(c,global,key);
        if(!has)has=JS_DefinePropertyValue(c,global,key,JS_DupValue(c,elements[id]),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
        JS_FreeAtom(c,key);
        if(has<0)return -1;
    }
    return 0;
}
static int script_parser_nodes(JSContext *c,unsigned original){
#ifdef LILT_OFFLINE_SURFACE
    size_t state_used=0;
    memset(state_text,0,sizeof state_text);
#endif
    for(unsigned k=0;k<page.scripts;k++){
        const ProgramInfo *s=program_info+k;script_node[k]=-1;
        if(!program_valid(s,original,k?program_info[k-1].order:0))return -1;
        if(s->kind==MODULE_PRELOAD)continue;
        if(page.count>=NODES||parser_script_count>=SCRIPT_LIMIT)return -1;
        if(s->parent<original&&page.nodes[s->parent].order>=s->order)return -1;
        unsigned i=page.count++;script_node[k]=(int)i;parser_script_count++;
        JNode *n=&page.nodes[i];memset(n,0,sizeof *n);
        n->index=ORIGINAL_ROOT;n->order=s->order;n->parent=DETACHED;
        if(n->order>serial)serial=n->order;
        strcpy(n->name,"script");
        if(s->bits&PS_ID){strcpy(n->id,s->id);n->present|=1;}
        if(s->bits&PS_CLASS){strcpy(n->classes,s->classes);n->present|=2;}
        /* Avoid treating bytes obtained for an external resource as inline
         * content. Large inline sources stay outside bounded DOM strings. */
        size_t size=page.offsets[k+1]-page.offsets[k];
#if defined(LILT_TEST_NETWORK) || defined(LILT_OFFLINE_PAIR)
        if(!page.descriptor[k])
#endif
        if(!(s->bits&PS_SRC)&&!*s->url&&size<=TEXT)memcpy(n->text,source_bytes+page.offsets[k],size);
#ifdef LILT_OFFLINE_SURFACE
        if(s->kind==SCRIPT_STATE){
            if(!size||size-1>STATE_ITEM||size-1>STATE_TOTAL-state_used)return -1;
            state_used+=size-1;
            if(size>TEXT)state_text[i]=source_bytes+page.offsets[k];
        }
#endif
#ifdef LILT_TEST_NETWORK
        dynamic_inert(i);
#endif
        if(init_node(c,i))return -1;
        const char *fields[]={"src","type","integrity","crossorigin","async","defer",NULL,NULL,
                              "fetchpriority","referrerpolicy","charset","nomodule"};
        const char *values[]={s->source,s->type,s->integrity,s->crossorigin,"","",NULL,NULL,
                              s->priority,s->referrer,s->charset,""};
        for(unsigned j=0;j<sizeof fields/sizeof fields[0];j++){
#ifdef LILT_TYPED_FIXTURE
            if(!j&&(s->bits&PS_SRC)){
                /* A parser-owned, already authorized resource has immutable
                 * source metadata before the first script runs. Seed the
                 * fresh attribute map directly, never invoking a page setter
                 * or creating a dynamic loading capability. */
                AttrMap *m=attr_maps+i;
                int checked=s->kind==CLASSIC_SYNC;
#ifdef LILT_PRIVATE_SINGLE_ARM
#if !defined(LILT_BOOTSTRAP_SESSION) || defined(LILT_TEST_NETWORK) || defined(LILT_BUNDLE_FRAME)
#error The original defer and async descriptors belong only to the sealed private-lease guest
#endif
                checked|=s->kind==CLASSIC_DEFER||s->kind==CLASSIC_ASYNC;
#endif
                if(!checked||!(s->bits&PS_INTEGRITY)||!*s->integrity||
                   !*s->source||!*s->url||strlen(s->source)>=INLINE_CSS||
                   m->count>=ATTR_CAP||attr_lookup(i,"","src"))return -1;
                g_autofree char *resolved=resolve_url(page.address,s->source);
                if(!resolved||strcmp(resolved,s->url))return -1;
                DomAttr *src=m->a+m->count++;
                strcpy(src->name,"src");src->ns[0]=0;strcpy(src->value,s->source);
                continue;
            }
#endif
            if(fields[j]&&(s->bits&(1u<<j))&&write_attr(c,i,NULL,"",fields[j],values[j]))return -1;
        }
    }
    return 0;
}
#endif
