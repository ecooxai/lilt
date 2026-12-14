#ifndef LILT_DOM_ATTR_NODES_H
#define LILT_DOM_ATTR_NODES_H
/* These objects are realm-local values only. They share the attribute
 * mutation pipeline and renderer serialization whitelist with setAttribute.
 * Materializing a handle never binds input, fetch or script capability. */
static int attr_qualified(JSContext *c,const char *key,const char *ns){
    const char *colon=strchr(key,':');
    if(colon&&(!*ns||colon==key||!colon[1]||strchr(colon+1,':'))){
        throw_dom(c,"NamespaceError","Invalid qualified name");return -1;
    }
    if((!strncmp(key,"xml:",4)&&strcmp(ns,"http://www.w3.org/XML/1998/namespace"))||
       ((!strcmp(key,"xmlns")||!strncmp(key,"xmlns:",6))!=(strcmp(ns,"http://www.w3.org/2000/xmlns/")==0))){
        throw_dom(c,"NamespaceError","Reserved namespace");return -1;
    }
    return 0;
}
static AttrHandle *attr_receiver(JSValueConst obj){
    if(!JS_IsObject(obj))return NULL;
    for(unsigned j=0;j<attr_count;j++)if(identical(obj,attr_handles[j]->obj))return attr_handles[j];
    return NULL;
}
static JSValue attr_alloc(JSContext *c,int element,int doc,const DomAttr *data){
    if(attr_count>=ATTR_HANDLES)return JS_ThrowRangeError(c,"Attribute node budget");
    AttrHandle *h=js_malloc(c,sizeof *h);if(!h)return JS_EXCEPTION;
    h->obj=JS_NewObjectProto(c,ce_attr);
    if(JS_IsException(h->obj)){js_free(c,h);return JS_EXCEPTION;}
    h->data=*data;h->element=element;h->doc=doc;
    attr_handles[attr_count++]=h;
    return JS_DupValue(c,h->obj);
}
static JSValue attr_materialize(JSContext *c,int element,DomAttr *a){
    AttrHandle *h=attached_attr((unsigned)element,a);
    if(h)return JS_DupValue(c,h->obj);
    return attr_alloc(c,element,owner_of(element),a);
}
static JSValue attr_node_create(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int ns){
    int doc=node_id(self);
    if(!(doc>=0&&!strcmp(page.nodes[doc].name,"#document"))&&!identical(self,ev_doc))
        return JS_ThrowTypeError(c,"Expected a document");
    if(argc<1+ns)return JS_ThrowTypeError(c,"Missing attribute name");
    DomAttr data={0};
    if(ns&&!JS_IsNull(argv[0])&&!JS_IsUndefined(argv[0])&&!attr_copy(c,data.ns,sizeof data.ns,argv[0]))return JS_EXCEPTION;
    if(!attr_copy(c,data.name,sizeof data.name,argv[ns]))return JS_EXCEPTION;
    if(!valid_name(data.name))return throw_dom(c,"InvalidCharacterError","Invalid attribute name");
    if(ns&&attr_qualified(c,data.name,data.ns)<0)return JS_EXCEPTION;
    if(!ns)for(char *p=data.name;*p;p++)*p=(char)tolower((unsigned char)*p);
    return attr_alloc(c,-1,doc,&data);
}
static JSValue attr_node_op(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    int i=node_id(self);
    if(i<0||*page.nodes[i].name=='#')return JS_ThrowTypeError(c,"Expected an element");
    if(argc<1+(op==1))return JS_ThrowTypeError(c,"Missing attribute node argument");
    if(op<2){
        char ns[URI_CAP]={0},key[NAME_CAP];
        if(op&&!JS_IsNull(argv[0])&&!JS_IsUndefined(argv[0])&&!attr_copy(c,ns,sizeof ns,argv[0]))return JS_EXCEPTION;
        if(!attr_copy(c,key,sizeof key,argv[op]))return JS_EXCEPTION;
        if(!op)for(char *p=key;*p;p++)*p=(char)tolower((unsigned char)*p);
        DomAttr *a=attr_lookup(i,op?ns:NULL,key);return a?attr_materialize(c,i,a):JS_NULL;
    }
    AttrHandle *h=attr_receiver(argv[0]);
    if(!h)return JS_ThrowTypeError(c,"Expected Attr");
    DomAttr *a=attr_lookup(i,h->data.ns,attr_local(&h->data));
    if(op==4){
        if(!a||h->element!=i)return throw_dom(c,"NotFoundError","Attribute is not attached here");
        if(write_attr(c,i,a,a->ns,a->name,NULL)<0)return JS_EXCEPTION;
        return JS_DupValue(c,h->obj);
    }
    if(h->element==i)return JS_DupValue(c,h->obj);
    if(h->element>=0)return throw_dom(c,"InUseAttributeError","Attribute already in use");
    JSValue previous=a?attr_materialize(c,i,a):JS_NULL;
    if(JS_IsException(previous))return previous;
    if(write_attr_from(c,i,a,h->data.ns,h->data.name,h->data.value,h)<0){
        JS_FreeValue(c,previous);return JS_EXCEPTION;
    }
    return previous;
}
static JSValue attr_detail(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int key){
    AttrHandle *h=attr_receiver(self);if(!h)return JS_ThrowTypeError(c,"Expected Attr receiver");
    DomAttr *a=&h->data;
    if(key>=100){
        if(!argc)return JS_ThrowTypeError(c,"Missing attribute value");
        char v[INLINE_CSS]={0};
        if((key==100||!JS_IsNull(args[0]))&&!attr_copy(c,v,sizeof v,args[0]))return JS_EXCEPTION;
        /* String conversion can move this attr or replace its owner. */
        if(h->element<0){strcpy(a->value,v);return JS_UNDEFINED;}
        DomAttr *actual=attr_lookup(h->element,a->ns,attr_local(a));
        if(!actual)return throw_dom(c,"InvalidStateError","Attribute detached");
        if(write_attr(c,h->element,actual,a->ns,a->name,v))return JS_EXCEPTION;
        return JS_UNDEFINED;
    }
    int doc=h->element<0?h->doc:owner_of(h->element);
    const char *colon=*a->ns?strchr(a->name,':'):NULL;
    switch(key){
    case 0:case 1:case 2:return JS_NewString(c,a->value);
    case 3:case 4:return JS_NewString(c,a->name);
    case 5:return JS_NewString(c,attr_local(a));
    case 6:return colon?JS_NewStringLen(c,a->name,(size_t)(colon-a->name)):JS_NULL;
    case 7:return *a->ns?JS_NewString(c,a->ns):JS_NULL;
    case 8:return h->element<0?JS_NULL:JS_DupValue(c,elements[h->element]);
    case 9:return JS_DupValue(c,doc<0?ev_doc:elements[doc]);
    case 10:return JS_NewInt32(c,2);
    case 11:return JS_TRUE;
    case 12:return JS_FALSE;
    default:return JS_NULL;
    }
}
static JSValue attr_clone(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    (void)argc;(void)args;(void)op;
    AttrHandle *h=attr_receiver(self);if(!h)return JS_ThrowTypeError(c,"Expected Attr receiver");
    return attr_alloc(c,-1,h->element<0?h->doc:owner_of(h->element),&h->data);
}
static int attr_node_prototype(JSContext *c){
    const char *fields[]={"value","nodeValue","textContent","name","nodeName","localName","prefix","namespaceURI",
                          "ownerElement","ownerDocument","nodeType","specified","isConnected","parentNode",
                          "parentElement","firstChild","lastChild","nextSibling","previousSibling",NULL};
    for(int j=0;fields[j];j++){
        JSAtom key=JS_NewAtom(c,fields[j]);
        int rc=JS_DefinePropertyGetSet(c,ce_attr,key,
            JS_NewCFunctionMagic(c,attr_detail,fields[j],0,JS_CFUNC_generic_magic,j),
            j<3?JS_NewCFunctionMagic(c,attr_detail,fields[j],1,JS_CFUNC_generic_magic,100+j):JS_UNDEFINED,
            JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
        JS_FreeAtom(c,key);if(rc<0)return -1;
    }
    method(c,ce_attr,"cloneNode",attr_clone,0,0);return 0;
}
static void attr_nodes_finish(JSContext *c){
    while(attr_count){AttrHandle *h=attr_handles[--attr_count];JS_FreeValue(c,h->obj);js_free(c,h);}
}
#endif
