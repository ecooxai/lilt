#ifndef LILT_DOM_ATTRS_H
#define LILT_DOM_ATTRS_H
/* Isolated DOM attributes. Never interpret attributes as URLs, handlers, file
 * names or UI capabilities. Only presentation fields and approved data keys
 * can cross the validation boundary into the renderer. Each element has a
 * fixed attribute budget. Detached records live until this document ends. */
enum { ATTR_CAP=24, NAME_CAP=96, URI_CAP=160 };
typedef struct { char name[NAME_CAP],ns[URI_CAP],value[INLINE_CSS]; } DomAttr;
typedef struct { unsigned count; DomAttr a[ATTR_CAP]; } AttrMap;
static AttrMap attr_maps[NODES];
static const char *core_names[]={"id","class","style","media"};
static const char *core_fields[]={"id","className","cssText","media"};
static const size_t core_limits[]={128,256,INLINE_CSS,128};
static const char *attr_local(DomAttr *a){
    const char *colon=*a->ns?strchr(a->name,':'):NULL;
    return colon?colon+1:a->name;
}
static DomAttr *attr_lookup(unsigned i,const char *ns,const char *name){
    if(i>=page.count)return NULL;
    AttrMap *m=&attr_maps[i];
    for(unsigned k=0;k<m->count;k++){
        DomAttr *a=&m->a[k];
        if(ns?(!strcmp(a->ns,ns)&&!strcmp(attr_local(a),name)):!strcmp(a->name,name))return a;
    }
    return NULL;
}
static const char *attr_value(unsigned i,const char *name){
    DomAttr *a=attr_lookup(i,"",name);
    return a?a->value:NULL;
}
static int valid_name(const char *s){
    return *s&&!strpbrk(s," \n\r\t\f/>=");
}
static int write_attr(JSContext *c,unsigned i,DomAttr *a,const char *ns,const char *name,const char *value){
    AttrMap *m=&attr_maps[i];
    if(!value){
        if(a){unsigned pos=(unsigned)(a-m->a);m->count--;memmove(a,a+1,(m->count-pos)*sizeof *a);}
        return 0;
    }
    size_t cap=INLINE_CSS;
    if(!*ns)for(int k=0;k<4;k++)if(!strcmp(name,core_names[k]))cap=core_limits[k];
    if(strlen(value)>=cap||strlen(name)>=NAME_CAP||strlen(ns)>=URI_CAP||(!a&&m->count>=ATTR_CAP)){
        JS_ThrowRangeError(c,"Attribute budget exceeded");return -1;
    }
    if(!a)a=&m->a[m->count++];
    if(name!=a->name)strcpy(a->name,name);
    if(ns!=a->ns)strcpy(a->ns,ns);
    strcpy(a->value,value);
#ifdef LILT_TEST_NETWORK
    if(!*ns&&!strcmp(name,"src"))dynamic_prepare(i);
#endif
    return 0;
}
/* Reflection descriptors keep IDL writes, tokens, style and selectors in sync.
 * The bound numeric node index is created by C, not read from script input. */
static JSValue attr_reflect(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op,JSValue *bound){
    (void)self;
    int i=JS_VALUE_GET_INT(bound[0]),k=op%4;
    const char *name=core_names[k];
    DomAttr *a=attr_lookup((unsigned)i,"",name);
    if(op<4)return JS_NewString(c,a?a->value:"");
    if(!argc)return JS_ThrowTypeError(c,"Missing attribute value");
    size_t len=0;const char *v=JS_ToCStringLen(c,&len,argv[0]);
    if(!v)return JS_EXCEPTION;
    /* Conversion may execute user code and invalidate an earlier lookup. */
    a=attr_lookup((unsigned)i,"",name);
    int ok;
    if(memchr(v,0,len)){JS_ThrowRangeError(c,"NUL in attribute");ok=0;}
    else ok=write_attr(c,i,a,"",name,v)==0;
    JS_FreeCString(c,v);return ok?JS_UNDEFINED:JS_EXCEPTION;
}
static JSValue attr_meta(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    (void)argc;(void)argv;
    int i=node_id(self);if(i<0)return JS_ThrowTypeError(c,"Not an element");
    AttrMap *m=attr_maps+i;
    if(op==0)return JS_NewBool(c,m->count!=0);
    JSValue list=JS_NewArray(c);if(JS_IsException(list))return list;
    for(unsigned k=0;k<m->count;k++){
        DomAttr *a=&m->a[k];JSValue item;
        if(op==1)item=JS_NewString(c,a->name);
        else{
            item=JS_NewObject(c);setstr(c,item,"name",a->name);setstr(c,item,"value",a->value);
            setstr(c,item,"localName",attr_local(a));setstr(c,item,"nodeName",a->name);setstr(c,item,"nodeValue",a->value);
            JS_SetPropertyStr(c,item,"namespaceURI",*a->ns?JS_NewString(c,a->ns):JS_NULL);
            const char *colon=*a->ns?strchr(a->name,':'):NULL;
            JS_SetPropertyStr(c,item,"prefix",colon?JS_NewStringLen(c,a->name,(size_t)(colon-a->name)):JS_NULL);
            JS_SetPropertyStr(c,item,"ownerElement",JS_DupValue(c,self));
            JS_SetPropertyStr(c,item,"nodeType",JS_NewInt32(c,2));
        }
        if(JS_SetPropertyUint32(c,list,k,item)<0){JS_FreeValue(c,list);return JS_EXCEPTION;}
    }
    return list;
}
static int attr_copy(JSContext *c,char *to,size_t cap,JSValueConst v){
    size_t len=0;const char *p=JS_ToCStringLen(c,&len,v);
    if(!p)return 0;
    if(len>=cap||memchr(p,0,len)){JS_FreeCString(c,p);JS_ThrowRangeError(c,"Attribute field too long");return 0;}
    memcpy(to,p,len+1);JS_FreeCString(c,p);return 1;
}
static JSValue attr_op(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    int i=node_id(self),qualified=mode>=5,op=mode%5;
    if(i<0)return JS_ThrowTypeError(c,"Not an element");
    if(argc<1+qualified+(op==1))return JS_ThrowTypeError(c,"Missing attribute");
    char ns[URI_CAP]={0},key[NAME_CAP],value[INLINE_CSS]={0};
    if(qualified&&!JS_IsNull(argv[0])&&!JS_IsUndefined(argv[0])&&!attr_copy(c,ns,sizeof ns,argv[0]))return JS_EXCEPTION;
    if(!attr_copy(c,key,sizeof key,argv[qualified]))return JS_EXCEPTION;
    if(op==1&&!attr_copy(c,value,sizeof value,argv[qualified+1]))return JS_EXCEPTION;
    if(!qualified)for(char *q=key;*q;q++)*q=(char)tolower((unsigned char)*q);
    if((op==1||op==4)&&!valid_name(key))return throw_dom(c,"InvalidCharacterError","Invalid attribute name");
    const char *local=key;
    if(qualified&&op==1){
        const char *colon=strchr(key,':');
        if(colon){
            if(!*ns||colon==key||!colon[1]||strchr(colon+1,':'))
                return throw_dom(c,"NamespaceError","Invalid qualified name");
            local=colon+1;
        }
        if((!strncmp(key,"xml:",4)&&strcmp(ns,"http://www.w3.org/XML/1998/namespace"))||
           ((!strcmp(key,"xmlns")||!strncmp(key,"xmlns:",6))!=(strcmp(ns,"http://www.w3.org/2000/xmlns/")==0)))
            return throw_dom(c,"NamespaceError","Reserved namespace");
    }
    DomAttr *a=attr_lookup((unsigned)i,qualified?ns:NULL,local);
    if(op==0)return a?JS_NewString(c,a->value):JS_NULL;
    if(op==3)return JS_NewBool(c,a!=NULL);
    int remove=op==2;
    if(op==4){
        int want=argc>1?JS_ToBool(c,argv[1]):!a;
        if(want==(a!=NULL))return JS_NewBool(c,want);
        remove=!want;
    }
    if(write_attr(c,(unsigned)i,a,(!qualified&&a)?a->ns:ns,key,remove?NULL:value))return JS_EXCEPTION;
    return op==4?JS_NewBool(c,!remove):JS_UNDEFINED;
}
static int attr_init(JSContext *c,unsigned i,JSValue o,JSValue style){
    JNode *n=&page.nodes[i];JSValue bound=JS_NewInt32(c,(int)i);
    const char *values[]={n->id,n->classes,n->style,n->media};
    for(int k=0;k<4;k++){
        if((n->present&(1u<<k))&&write_attr(c,i,NULL,"",core_names[k],values[k]))return -1;
        if(k==3&&strcmp(n->name,"style"))continue;
        JSAtom key=JS_NewAtom(c,core_fields[k]);
        int ok=JS_DefinePropertyGetSet(c,k==2?style:o,key,
            JS_NewCFunctionData(c,attr_reflect,0,k,1,&bound),JS_NewCFunctionData(c,attr_reflect,1,k+4,1,&bound),JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,key);if(ok<0)return -1;
    }
    for(unsigned j=0;j<EXTRA_ATTRS;j++){
        JAttr *a=&n->attrs[j];
        if(a->present&&write_attr(c,i,NULL,"",a->name,a->value))return -1;
    }
    static const char *names[]={"getAttribute","setAttribute","removeAttribute","hasAttribute","toggleAttribute",
                                "getAttributeNS","setAttributeNS","removeAttributeNS","hasAttributeNS"};
    for(int op=0;op<9;op++)method(c,o,names[op],attr_op,1+(op>=5)+(op%5==1),op);
    method(c,o,"hasAttributes",attr_meta,0,0);method(c,o,"getAttributeNames",attr_meta,0,1);
    JSAtom key=JS_NewAtom(c,"attributes");
    int ok=JS_DefinePropertyGetSet(c,o,key,JS_NewCFunctionMagic(c,attr_meta,"attributes",0,JS_CFUNC_generic_magic,2),
                                   JS_UNDEFINED,JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,key);return ok<0?-1:0;
}
static int attr_flush(unsigned i){
    JNode *n=&page.nodes[i];AttrMap *m=&attr_maps[i];n->present=0;
    for(int k=0;k<4;k++)if(attr_value(i,core_names[k]))n->present|=(1u<<k);
    for(unsigned k=0;k<EXTRA_ATTRS;k++){
        JAttr *a=&n->attrs[k];
        if(!*a->name||!script_presentation(n->name,a->name))continue;
        const char *v=attr_value(i,a->name);a->present=v!=NULL;
        if(v){if(strlen(v)>=sizeof a->value)return -1;strcpy(a->value,v);}
    }
    for(unsigned k=0;k<m->count;k++){
        DomAttr *a=&m->a[k];
        if(*a->ns||!script_presentation(n->name,a->name))continue;
        unsigned j=0;while(j<EXTRA_ATTRS&&*n->attrs[j].name&&strcmp(n->attrs[j].name,a->name))j++;
        if(j==EXTRA_ATTRS||strlen(a->name)>=sizeof n->attrs[j].name||strlen(a->value)>=sizeof n->attrs[j].value)return -1;
        JAttr *slot=&n->attrs[j];slot->present=1;strcpy(slot->name,a->name);strcpy(slot->value,a->value);
    }
    return 0;
}
#endif
