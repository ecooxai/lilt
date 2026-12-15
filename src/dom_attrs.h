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
/* Attr nodes are materialized lazily. Their identity survives compaction of
 * an element's small attribute map, detachment and subsequent reassignment. */
enum { ATTR_HANDLES=512 };
typedef struct { JSValue obj; DomAttr data; int element,doc; } AttrHandle;
static AttrHandle *attr_handles[ATTR_HANDLES];
static unsigned attr_count;
static int owner_of(int i);
static AttrHandle *attached_attr(unsigned i,DomAttr *a){
    if(!a)return NULL;
    for(unsigned j=0;j<attr_count;j++){
        AttrHandle *h=attr_handles[j];
        if(h->element==(int)i&&!strcmp(h->data.ns,a->ns)&&!strcmp(attr_local(&h->data),attr_local(a)))return h;
    }
    return NULL;
}
static int named_refresh(JSContext *,unsigned);
static int decl_refresh(JSContext *,unsigned,const char *);
static JSValue decl_text(JSContext *,int,const char *);
static int write_attr_from(JSContext *c,unsigned i,DomAttr *a,const char *ns,const char *name,
                           const char *value,AttrHandle *replacement){
#ifdef LILT_TYPED_FIXTURE
    if(value&&!strcmp(page.nodes[i].name,"script")&&!strcasecmp(name,"src")){
        JS_ThrowTypeError(c,"No dynamic script URL");return -1;
    }
#endif
#ifdef LILT_ISOLATED_ENTRY
    if(value&&(!strncasecmp(name,"on",2)||!strcasecmp(name,"srcdoc"))){
        JS_ThrowTypeError(c,"String handler is not supported");return -1;
    }
#endif
    AttrHandle *bound=attached_attr(i,a);
    AttrMap *m=&attr_maps[i];
    DomAttr prior;
    int custom=ce_has_attrs(i),css=!*ns&&!strcmp(name,"style");
    if(custom&&a)prior=*a;
    if(!value){
        if(a&&mo_queue(c,(int)i,MO_ATTR,attr_local(a),a->ns,a->value,NULL,0,NULL,0,-1,-1))return -1;
        if(bound){bound->doc=owner_of((int)i);bound->element=-1;}
        if(a){unsigned pos=(unsigned)(a-m->a);m->count--;memmove(a,a+1,(m->count-pos)*sizeof *a);}
        if(a&&css&&decl_refresh(c,i,NULL))return -1;
        if(a&&named_refresh(c,i))return -1;
        if(a&&shadow_count&&shadow_sync(c)<0)return -1;
        if(custom&&a)return ce_attribute(c,(int)i,attr_local(&prior),prior.ns,prior.value,NULL);
        return 0;
    }
    size_t cap=INLINE_CSS;
    if(!*ns)for(int k=0;k<4;k++)if(!strcmp(name,core_names[k]))cap=core_limits[k];
    if(strlen(value)>=cap||strlen(name)>=NAME_CAP||strlen(ns)>=URI_CAP||(!a&&m->count>=ATTR_CAP)){
        JS_ThrowRangeError(c,"Attribute budget exceeded");return -1;
    }
    const char *colon=*ns?strchr(name,':'):NULL;
    if(mo_queue(c,(int)i,MO_ATTR,colon?colon+1:name,ns,a?a->value:NULL,NULL,0,NULL,0,-1,-1))return -1;
    int exists=a!=NULL;
    if(!a&&!*ns&&!strcmp(name,"async")&&!strcmp(page.nodes[i].name,"script"))script_force_async[i]=0;
    if(!a)a=&m->a[m->count++];
    if(name!=a->name)strcpy(a->name,name);
    if(ns!=a->ns)strcpy(a->ns,ns);
    if(a->value!=value)strcpy(a->value,value);
    if(replacement){
        if(bound&&bound!=replacement){bound->doc=owner_of((int)i);bound->element=-1;}
        bound=replacement;bound->element=(int)i;
    }
    if(bound)bound->data=*a;
    if(css&&decl_refresh(c,i,a->value))return -1;
    if(named_refresh(c,i))return -1;
#ifdef LILT_TEST_NETWORK
    if(!*ns&&!strcmp(name,"src"))dynamic_prepare(i);
#endif
    if(shadow_count&&!*ns&&(!strcmp(name,"name")||!strcmp(name,"slot"))&&shadow_sync(c)<0)return -1;
    if(custom)return ce_attribute(c,(int)i,attr_local(a),a->ns,exists?prior.value:NULL,value);
    return 0;
}
static int write_attr(JSContext *c,unsigned i,DomAttr *a,const char *ns,const char *name,const char *value){
    return write_attr_from(c,i,a,ns,name,value,NULL);
}
/* Resolve the actual Web IDL receiver, not a JS-supplied index and not the
 * first owner of a borrowed getter/setter. One copy per realm avoids a pair
 * of new native functions for every property on every DOM node. CSS text
 * has its own wrapper; only an exact registered style object can mutate it. */
static JSValue attr_styles[NODES],attr_hooks[8];
static unsigned attr_nhooks;
static void attr_finish(JSContext *c){
    for(unsigned i=0;i<page.count;i++)JS_FreeValue(c,attr_styles[i]);
    for(unsigned i=0;i<attr_nhooks;i++)JS_FreeValue(c,attr_hooks[i]);
    attr_nhooks=0;
}
static JSValue attr_reflect(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    int k=op%4,i=-1;
    if(k==2){
        for(unsigned j=0;j<page.count;j++)if(vm_same_object(self,attr_styles[j])){i=(int)j;break;}
    }else i=node_id(self);
    if(i<0||(k==3&&strcmp(page.nodes[i].name,"style")))
        return JS_ThrowTypeError(c,"Invalid attribute receiver");
    const char *name=core_names[k];
    DomAttr *a=attr_lookup((unsigned)i,"",name);
    if(op==2)return decl_text(c,-1,a?a->value:"");
    if(op<4)return JS_NewString(c,a?a->value:"");
    if(!argc)return JS_ThrowTypeError(c,"Missing attribute value");
    size_t len=0;const char *v=JS_ToCStringLen(c,&len,argv[0]);
    if(!v)return JS_EXCEPTION;
    /* Conversion may execute user code and invalidate an earlier lookup. */
    a=attr_lookup((unsigned)i,"",name);
    int ok;
    if(memchr(v,0,len)){JS_ThrowRangeError(c,"NUL in attribute");ok=0;}
    else if(op==6){
        JSValue result=decl_text(c,i,JS_IsNull(argv[0])?"":v);
        JS_FreeCString(c,v);return result;
    }else ok=write_attr(c,i,a,"",name,v)==0;
    JS_FreeCString(c,v);return ok?JS_UNDEFINED:JS_EXCEPTION;
}
static int attr_copy(JSContext *c,char *to,size_t cap,JSValueConst v){
    size_t len=0;const char *p=JS_ToCStringLen(c,&len,v);
    if(!p)return 0;
    if(len>=cap||memchr(p,0,len)){JS_FreeCString(c,p);JS_ThrowRangeError(c,"Attribute field too long");return 0;}
    memcpy(to,p,len+1);JS_FreeCString(c,p);return 1;
}
#include "dom_attr_nodes.h"
#include "dom_named.h"
static JSValue attr_meta(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    (void)argc;(void)argv;
    int i=node_id(self);if(i<0)return JS_ThrowTypeError(c,"Not an element");
    AttrMap *m=attr_maps+i;
    if(op==0)return JS_NewBool(c,m->count!=0);
    if(op==2)return named_view(c,(unsigned)i);
    JSValue list=JS_NewArray(c);if(JS_IsException(list))return list;
    for(unsigned k=0;k<m->count;k++){
        JSValue item=JS_NewString(c,m->a[k].name);
        if(JS_IsException(item)){JS_FreeValue(c,list);return JS_EXCEPTION;}
        if(JS_SetPropertyUint32(c,list,k,item)<0){JS_FreeValue(c,list);return JS_EXCEPTION;}
    }
    return list;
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
        if(attr_qualified(c,key,ns)<0)return JS_EXCEPTION;
        const char *colon=strchr(key,':');if(colon)local=colon+1;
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
/* The DOM attribute stores exactly what the script assigns. Enumerated IDL
 * getters fall back independently; registration cannot change native input
 * privileges, submit actions, or install a new URL in the host. */
static JSValue anchor_href(JSContext *c,const char *v);
static const char *reflected_attrs[]={"title","lang","name","placeholder","for","type","alt","slot","href"};
static JSValue attr_idl(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    int i=node_id(self);if(i<0)return JS_ThrowTypeError(c,"Expected an element");
    const char *key=reflected_attrs[op/2];
    if(op%2){
        char buf[INLINE_CSS];
        if(!argc)return JS_ThrowTypeError(c,"Missing value");
        if(!attr_copy(c,buf,sizeof buf,argv[0]))return JS_EXCEPTION;
        DomAttr *old=attr_lookup(i,"",key);
        return write_attr(c,i,old,"",key,buf)?JS_EXCEPTION:JS_UNDEFINED;
    }
    const char *v=attr_value(i,key);
    if(!strcmp(key,"href")&&v)return anchor_href(c,v);
    if(!strcmp(key,"type")){
        static const char *inputs[]={"text","hidden","search","tel","url","email","password","date","month",
            "week","time","datetime-local","number","range","color","checkbox","radio","file","submit",
            "image","reset","button",NULL};
        static const char *buttons[]={"submit","reset","button",NULL};
        const char **names=!strcmp(page.nodes[i].name,"input")?inputs:buttons;
        if(v)for(int j=0;names[j];j++)if(!strcasecmp(v,names[j]))return JS_NewString(c,names[j]);
        return JS_NewString(c,names[0]);
    }
    return JS_NewString(c,v?v:"");
}
static int attr_idl_init(JSContext *c,unsigned i,JSValue o){
    const char *tag=page.nodes[i].name;
    if(*tag=='#')return 0;
    int input=!strcmp(tag,"input"),button=!strcmp(tag,"button"),area=!strcmp(tag,"textarea");
    const int want[]={1,1,input||button||area||!strcmp(tag,"select")||!strcmp(tag,"form")||!strcmp(tag,"img")||!strcmp(tag,"slot"),
                      input||area,!strcmp(tag,"label"),input||button,input||!strcmp(tag,"img"),1,
                      !strcmp(tag,"a")||!strcmp(tag,"area")};
    for(unsigned j=0;j<sizeof want/sizeof *want;j++){
        if(!want[j])continue;
        const char *name=j==4?"htmlFor":reflected_attrs[j];
        JSAtom key=JS_NewAtom(c,name);
        int ok=JS_DefinePropertyGetSet(c,o,key,
            JS_NewCFunctionMagic(c,attr_idl,name,0,JS_CFUNC_generic_magic,j*2),
            JS_NewCFunctionMagic(c,attr_idl,name,1,JS_CFUNC_generic_magic,j*2+1),
            JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
        JS_FreeAtom(c,key);if(ok<0)return -1;
    }
    return 0;
}
static int attr_init(JSContext *c,unsigned i,JSValue o,JSValue style){
    if(attr_idl_init(c,i,o)<0)return -1;
    JNode *n=&page.nodes[i];
    attr_styles[i]=JS_DupValue(c,style);
    while(attr_nhooks<8){
        unsigned j=attr_nhooks;
        JSValue fn=JS_NewCFunctionMagic(c,attr_reflect,core_fields[j%4],j>=4,JS_CFUNC_generic_magic,(int)j);
        if(JS_IsException(fn))return -1;
        attr_hooks[attr_nhooks++]=fn;
    }
    const char *values[]={n->id,n->classes,n->style,n->media};
    for(int k=0;k<4;k++){
        if((n->present&(1u<<k))&&write_attr(c,i,NULL,"",core_names[k],values[k]))return -1;
        if(k==3&&strcmp(n->name,"style"))continue;
        JSAtom key=JS_NewAtom(c,core_fields[k]);
        int ok=JS_DefinePropertyGetSet(c,k==2?style:o,key,
            JS_DupValue(c,attr_hooks[k]),JS_DupValue(c,attr_hooks[k+4]),JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,key);if(ok<0)return -1;
    }
    for(unsigned j=0;j<EXTRA_ATTRS;j++){
        JAttr *a=&n->attrs[j];
        if(a->present&&write_attr(c,i,NULL,"",a->name,a->value))return -1;
    }
    static const char *names[]={"getAttribute","setAttribute","removeAttribute","hasAttribute","toggleAttribute",
                                "getAttributeNS","setAttributeNS","removeAttributeNS","hasAttributeNS"};
    for(int op=0;op<9;op++)method(c,o,names[op],attr_op,1+(op>=5)+(op%5==1),op);
    if(*n->name!='#'){
        const char *node_ops[]={"getAttributeNode","getAttributeNodeNS","setAttributeNode","setAttributeNodeNS","removeAttributeNode"};
        for(int op=0;op<5;op++)method(c,o,node_ops[op],attr_node_op,op==1?2:1,op);
    }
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
