#ifndef LILT_DOM_RECT_H
#define LILT_DOM_RECT_H
/* Geometry Interfaces. A realm-private WeakMap keeps ordinary DOMRects
 * collectible. Only pre-script intrinsics and the four scalar values are
 * retained, never an author object, a DOM pointer, or a native address. */
typedef struct {double x,y,w,h;} DomBox;
static const char *const rect_names[]={"x","y","width","height","top","right","bottom","left"};
static JSValue rect_proto[2],rect_slots,rect_get,rect_set,rect_list;
static double geometry_scroll;
static int geometry_read;
static double rect_number(const double *q,int k){
    if(k>=4&&isnan(q[(k&1)?2:3]))return NAN;
    if(k==4)return q[3]<0?q[1]+q[3]:q[1];
    if(k==5)return q[2]<0?q[0]:q[0]+q[2];
    if(k==6)return q[3]<0?q[1]:q[1]+q[3];
    if(k==7)return q[2]<0?q[0]+q[2]:q[0];
    return q[k];
}
static JSValue rect_make(JSContext *c,JSValueConst proto,int writable,const double v[4]){
    JSValue obj=JS_NewObjectProto(c,proto);
    if(JS_IsException(obj))return obj;
    JSValue keys=JS_NewObjectProto(c,JS_NULL);
    if(JS_IsException(keys))goto failed;
    for(int k=0;k<4;k++){
        if(JS_DefinePropertyValueStr(c,keys,rect_names[k],JS_NewFloat64(c,v[k]),JS_PROP_WRITABLE)<0)goto failed;
    }
    if(JS_DefinePropertyValueStr(c,keys,"mutable",JS_NewBool(c,writable),0)<0)goto failed;
    JSValueConst params[2]={obj,keys};
    JSValue result=JS_Call(c,rect_set,rect_slots,2,params);
    if(JS_IsException(result))goto failed;
    JS_FreeValue(c,result);JS_FreeValue(c,keys);
    return obj;
failed:
    JS_FreeValue(c,keys);JS_FreeValue(c,obj);return JS_EXCEPTION;
}
static JSValue rect_new(JSContext *c,DomBox r,int writable){
    double v[]={r.x,r.y,r.w,r.h};
    return rect_make(c,rect_proto[writable],writable,v);
}
static JSValue rect_ctor(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int mutable=mode&1,dict=mode&2;
    double q[4]={0};
    if(dict){
        JSValueConst input=argc?args[0]:JS_UNDEFINED;
        if(!JS_IsUndefined(input)&&!JS_IsNull(input)){
            if(!JS_IsObject(input))return JS_ThrowTypeError(c,"Expected a rectangle dictionary");
            const int order[]={3,2,0,1};
            for(int k=0;k<4;k++){
                int i=order[k];
                JSValue v=JS_GetPropertyStr(c,input,rect_names[i]);
                if(JS_IsException(v))return JS_EXCEPTION;
                int fail=!JS_IsUndefined(v)&&JS_ToFloat64(c,q+i,v)<0;
                JS_FreeValue(c,v);if(fail)return JS_EXCEPTION;
            }
        }
    }else{
        for(int i=0;i<argc&&i<4;i++)
            if(!JS_IsUndefined(args[i])&&JS_ToFloat64(c,q+i,args[i])<0)return JS_EXCEPTION;
    }
    JSValue p=dict?JS_UNDEFINED:JS_GetPropertyStr(c,self,"prototype");
    if(JS_IsException(p))return JS_EXCEPTION;
    JSValue out=rect_make(c,JS_IsObject(p)?p:rect_proto[mutable],mutable,q);
    JS_FreeValue(c,p);return out;
}
static JSValue rect_prop(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int key){
    JSValue storage=JS_Call(c,rect_get,rect_slots,1,&self);
    if(JS_IsException(storage))return JS_EXCEPTION;
    if(!JS_IsObject(storage)){
        JS_FreeValue(c,storage);return JS_ThrowTypeError(c,"Expected a DOMRectReadOnly");
    }
    if(key>=8&&key<12){
        JSValue mut=JS_GetPropertyStr(c,storage,"mutable");
        if(JS_IsException(mut)){JS_FreeValue(c,storage);return JS_EXCEPTION;}
        int allow=JS_ToBool(c,mut);JS_FreeValue(c,mut);
        if(!allow){JS_FreeValue(c,storage);return JS_ThrowTypeError(c,"Expected a DOMRect");}
        double value;
        int failed=JS_ToFloat64(c,&value,argc?args[0]:JS_UNDEFINED)<0||
            JS_SetPropertyStr(c,storage,rect_names[key-8],JS_NewFloat64(c,value))<0;
        JS_FreeValue(c,storage);return failed?JS_EXCEPTION:JS_UNDEFINED;
    }
    if(key<4){
        JSValue v=JS_GetPropertyStr(c,storage,rect_names[key]);JS_FreeValue(c,storage);return v;
    }
    double q[4];
    for(int k=0;k<4;k++){
        JSValue v=JS_GetPropertyStr(c,storage,rect_names[k]);
        int failed=JS_IsException(v)||JS_ToFloat64(c,q+k,v)<0;
        JS_FreeValue(c,v);
        if(failed){JS_FreeValue(c,storage);return JS_EXCEPTION;}
    }
    JS_FreeValue(c,storage);
    if(key<8)return JS_NewFloat64(c,rect_number(q,key));
    JSValue o=JS_NewObject(c);
    if(JS_IsException(o))return o;
    for(int k=0;k<8;k++)if(JS_DefinePropertyValueStr(c,o,rect_names[k],
            JS_NewFloat64(c,rect_number(q,k)),JS_PROP_C_W_E)<0){JS_FreeValue(c,o);return JS_EXCEPTION;}
    return o;
}
static JSValue rect_item(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)mode;int32_t index;
    if(!argc)return JS_ThrowTypeError(c,"Expected a rectangle index");
    if(JS_ToInt32(c,&index,argv[0])<0)return JS_EXCEPTION;
    JSValue o=index?JS_UNDEFINED:JS_GetPropertyStr(c,self,"0");
    return JS_IsUndefined(o)?JS_NULL:o;
}
static int rect_begin(JSContext *c,JSValue global){
    JSValue weak=JS_GetPropertyStr(c,global,"WeakMap");
    rect_slots=JS_CallConstructor(c,weak,0,NULL);
    JS_FreeValue(c,weak);if(JS_IsException(rect_slots))return -1;
    rect_get=JS_GetPropertyStr(c,rect_slots,"get");rect_set=JS_GetPropertyStr(c,rect_slots,"set");
    if(!JS_IsFunction(c,rect_get)||!JS_IsFunction(c,rect_set))return -1;
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    int failure=0;
    for(int i=0;i<2&&!failure;i++){
        const char *name=i?"DOMRect":"DOMRectReadOnly";
        rect_proto[i]=i?JS_NewObjectProto(c,rect_proto[0]):JS_NewObject(c);
        JSValue ctor=JS_NewCFunctionMagic(c,rect_ctor,name,0,JS_CFUNC_constructor_magic,i);
        if(JS_IsException(ctor)||JS_IsException(rect_proto[i])||
           JS_SetConstructor(c,ctor,rect_proto[i])<0||
           JS_DefinePropertyValue(c,rect_proto[i],key,JS_NewString(c,name),JS_PROP_CONFIGURABLE)<0){
            JS_FreeValue(c,ctor);failure=1;break;
        }
        if(i){
            JSValue parent=JS_GetPropertyStr(c,global,"DOMRectReadOnly");
            int bad=JS_IsException(parent)||JS_SetPrototype(c,ctor,parent)<0;
            JS_FreeValue(c,parent);if(bad){JS_FreeValue(c,ctor);failure=1;break;}
        }
        method(c,ctor,"fromRect",rect_ctor,0,2+i);
        if(JS_SetPropertyStr(c,global,name,ctor)<0){failure=1;break;}
        for(int k=0;k<(i?4:8);k++)
            if(shadow_property(c,rect_proto[i],rect_names[k],rect_prop,k,i?8+k:-1))failure=1;
    }
    JSValue obj=JS_GetPropertyStr(c,global,"Object"),base=JS_GetPropertyStr(c,obj,"prototype");
    JS_FreeValue(c,obj);
    if(!failure)failure=ce_interface(c,global,key,"DOMRectList",&rect_list,base,0);
    JS_FreeValue(c,base);
    JS_FreeAtom(c,key);if(failure)return -1;
    method(c,rect_proto[0],"toJSON",rect_prop,0,12);
    method(c,rect_list,"item",rect_item,1,0);
    JSValue array=JS_GetPropertyStr(c,params_array,"prototype");
    int failed=JS_DefinePropertyValue(c,rect_list,params_it,JS_GetProperty(c,array,params_it),
                                      JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)<0;
    JS_FreeValue(c,array);return failed?-1:0;
}
static void rect_end(JSContext *c){
    JS_FreeValue(c,rect_list);JS_FreeValue(c,rect_slots);JS_FreeValue(c,rect_get);JS_FreeValue(c,rect_set);
    JS_FreeValue(c,rect_proto[0]);JS_FreeValue(c,rect_proto[1]);
}
static int has_box(int id){
    return id>=0&&(unsigned)id<page.count&&page.nodes[id].box.present&&connected((unsigned)id);
}
static DomBox element_rect(int id){
    if(!has_box(id))return (DomBox){0};
    const ScriptBox *b=&page.nodes[id].box;return (DomBox){b->x,b->y-geometry_scroll,b->w,b->h};
}
static JSValue bounding_rect(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int list){
    (void)argc;(void)argv;
    int id=node_id(self);
    if(id<0||node_kind(page.nodes[id].name)!=1)return JS_ThrowTypeError(c,"Not an element");
    geometry_read=1;
    if(!list)return rect_new(c,element_rect(id),1);
    JSValue out=JS_NewObjectProto(c,rect_list);if(JS_IsException(out))return out;
    int n=has_box(id);
    if((n&&JS_DefinePropertyValueUint32(c,out,0,rect_new(c,element_rect(id),1),JS_PROP_ENUMERABLE)<0)||
       JS_DefinePropertyValueStr(c,out,"length",JS_NewInt32(c,n),0)<0){JS_FreeValue(c,out);return JS_EXCEPTION;}
    return out;
}
/* Query the last layout the host accepted, not the author-mutable style
 * strings. The first snapshot precedes synchronous JS; later snapshots
 * arrive only on the coalesced, ordered GTK layout channel. */
static JSValue metric_value(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    if(mode>=6){geometry_read=1;return JS_NewFloat64(c,mode==7?geometry_scroll:0);}
    int id=node_id(self);
    if(id<0||node_kind(page.nodes[id].name)!=1)return JS_ThrowTypeError(c,"Not an element");
    JNode *n=&page.nodes[id];
    if(mode>=4&&n->parent==ORIGINAL_ROOT&&!strcmp(n->name,"html"))
        return viewport_read(c,self,0,NULL,mode-4);
    geometry_read=1;
    if(!has_box(id))return JS_NewInt32(c,0);
    ScriptBox b=n->box;
    double v[]={b.x,b.y,b.w,b.h,b.cw,b.ch};
    return JS_NewFloat64(c,round(v[mode]));
}
static int metric_begin(JSContext *c,JSValue global){
    const char *names[]={"offsetLeft","offsetTop","offsetWidth","offsetHeight","clientWidth","clientHeight",
                         "scrollX","scrollY","pageXOffset","pageYOffset"};
    for(int k=0;k<10;k++)if(shadow_property(c,k<4?ce_html:k<6?ce_element:global,names[k],
                                      metric_value,k>=8?k-2:k,-1))return -1;
    return 0;
}
#endif
