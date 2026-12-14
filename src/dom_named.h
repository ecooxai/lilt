#ifndef LILT_DOM_NAMED_H
#define LILT_DOM_NAMED_H
/* The attribute map is live, but can never mint new attributes except through
 * the same checked Web IDL paths used by the element. Browser-owned integer
 * keys allow straightforward enumeration; named lookups use getNamedItem. */
static JSValue named_proto,named_views[NODES];
static unsigned char named_ready[NODES],named_count[NODES];
static int indexed_remove(JSContext *c,JSValueConst obj,unsigned j);
static int named_refresh(JSContext *c,unsigned i){
    if(!named_ready[i])return 0;
    JSValue o=named_views[i];AttrMap *m=attr_maps+i;
    for(unsigned j=0;j<m->count;j++){
        JSValue item=attr_materialize(c,(int)i,m->a+j);
        if(JS_IsException(item)||JS_DefinePropertyValueUint32(c,o,j,item,
            JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE)<0)return -1;
    }
    for(unsigned j=m->count;j<named_count[i];j++)if(indexed_remove(c,o,j))return -1;
    named_count[i]=(unsigned char)m->count;return 0;
}
static JSValue named_view(JSContext *c,unsigned i){
    if(!named_ready[i]){
        JSValue obj=JS_NewObjectProto(c,named_proto);
        if(JS_IsException(obj))return obj;
        named_views[i]=obj;named_ready[i]=1;
        if(named_refresh(c,i)){
            JS_FreeValue(c,obj);named_ready[i]=0;return JS_EXCEPTION;
        }
    }
    return JS_DupValue(c,named_views[i]);
}
static JSValue named_call(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    unsigned i=0;
    while(i<page.count&&(!named_ready[i]||!vm_same_object(self,named_views[i])))i++;
    if(i>=page.count)return JS_ThrowTypeError(c,"Expected a NamedNodeMap");
    if(op==7)return JS_NewInt32(c,(int)attr_maps[i].count);
    if(!argc)return JS_ThrowTypeError(c,"Missing attribute map argument");
    if(op==6){
        int32_t k;
        if(JS_ToInt32(c,&k,args[0])<0)return JS_EXCEPTION;
        return (unsigned)k<attr_maps[i].count?attr_materialize(c,(int)i,attr_maps[i].a+k):JS_NULL;
    }
    if(op<4)return attr_node_op(c,elements[i],argc,args,op);
    JSValue previous=attr_node_op(c,elements[i],argc,args,op-4);
    if(JS_IsException(previous))return JS_EXCEPTION;
    if(JS_IsNull(previous))return throw_dom(c,"NotFoundError","The attribute does not exist");
    JSValue result=attr_node_op(c,elements[i],1,&previous,4);
    JS_FreeValue(c,previous);return result;
}
static int named_methods(JSContext *c){
    static const char *const ops[]={"getNamedItem","getNamedItemNS","setNamedItem","setNamedItemNS",
                                    "removeNamedItem","removeNamedItemNS","item"};
    for(int i=0;i<7;i++)method(c,named_proto,ops[i],named_call,i==1||i==5?2:1,i);
    JSAtom key=JS_NewAtom(c,"length");
    int ok=JS_DefinePropertyGetSet(c,named_proto,key,JS_NewCFunctionMagic(c,named_call,
        "length",0,JS_CFUNC_generic_magic,7),JS_UNDEFINED,JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,key);
    if(ok<0)return -1;
    JSValue array=JS_GetPropertyStr(c,params_array,"prototype");
    int failed=JS_DefinePropertyValue(c,named_proto,params_it,JS_GetProperty(c,array,params_it),
                                        JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)<0;
    JS_FreeValue(c,array);return failed?-1:0;
}
static void named_finish(JSContext *c){
    for(unsigned j=0;j<page.count;j++)if(named_ready[j])JS_FreeValue(c,named_views[j]);
    JS_FreeValue(c,named_proto);
}
#endif
