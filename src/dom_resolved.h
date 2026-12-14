#ifndef LILT_DOM_RESOLVED_H
#define LILT_DOM_RESOLVED_H
/* Read the last committed, typed style projection, never the live renderer
 * or a page-provided parser. Each computed declaration is a new weak key.
 * Holding it across layout feedback tracks the same element, not its slot
 * in the serialized output. This does not force a synchronous layout. */
static JSValue style_base,style_slots,style_get,style_set;
static const char *const resolved_props[]={
    "background-color","border-bottom-left-radius","border-bottom-right-radius",
    "border-bottom-width","border-left-width","border-right-width","border-top-left-radius",
    "border-top-right-radius","border-top-width","box-sizing","color","display","font-size",
    "font-style","font-weight","height","left","letter-spacing","line-height","margin-bottom",
    "margin-left","margin-right","margin-top","opacity","overflow-x","overflow-y","padding-bottom",
    "padding-left","padding-right","padding-top","position","text-align","text-decoration-line",
    "text-indent","text-transform","top","visibility","white-space","width","writing-mode"
};
enum { RESOLVED_TOTAL=sizeof resolved_props/sizeof *resolved_props };
static JSValue readonly_style(JSContext *c){
    return throw_dom(c,"NoModificationAllowedError","Computed values are read-only");
}
/* -1 inline, -2 failure, NODES empty (unavailable pseudo-element). */
static int style_handle(JSContext *c,JSValueConst self){
    JSValue v=JS_Call(c,style_get,style_slots,1,&self);
    if(JS_IsException(v))return -2;
    if(JS_IsUndefined(v)){
        JS_FreeValue(c,v);
        for(unsigned i=0;i<page.count;i++)if(vm_same_object(self,attr_styles[i]))return -1;
        JS_ThrowTypeError(c,"Expected a CSS declaration");return -2;
    }
    int32_t id=0;int bad=JS_ToInt32(c,&id,v);JS_FreeValue(c,v);
    if(bad)return -2;
    if(id==NODES||(id>=0&&(unsigned)id<page.count))return id;
    JS_ThrowTypeError(c,"Invalid computed style key");return -2;
}
static int resolved_exists(int id){
    return id>=0&&(unsigned)id<page.count&&page.nodes[id].box.resolved.display&&connected((unsigned)id);
}
static void css_color_text(char text[64],uint32_t rgba){
    unsigned r=rgba>>24,g=(rgba>>16)&255,b=(rgba>>8)&255,a=rgba&255;
    if(a==255)snprintf(text,64,"rgb(%u, %u, %u)",r,g,b);
    else{
        double alpha=a/255.;
        for(int factor=10;factor<=1000;factor*=10){
            double decimal=round(alpha*factor)/factor;
            if(round(decimal*255)==a){alpha=decimal;break;}
        }
        snprintf(text,64,"rgba(%u, %u, %u, %.3g)",r,g,b,alpha);
    }
}
static JSValue resolved_color(JSContext *c,uint32_t rgba){
    char text[64];css_color_text(text,rgba);return JS_NewString(c,text);
}
static JSValue resolved_pixels(JSContext *c,double x){
    char text[48];snprintf(text,sizeof text,"%.7gpx",x==0?0:x);
    return JS_NewString(c,text);
}
static JSValue resolved_edges(JSContext *c,const float *v){
    unsigned n=v[1]!=v[3]?4:v[0]!=v[2]?3:v[0]!=v[1]?2:1;
    char text[160];size_t used=0;
    for(unsigned j=0;j<n;j++){
        int k=snprintf(text+used,sizeof text-used,"%s%.7gpx",j?" ":"",v[j]==0?0:v[j]);
        if(k<0||(size_t)k>=sizeof text-used)return JS_ThrowRangeError(c,"CSS length serialization");
        used+=(size_t)k;
    }
    return JS_NewString(c,text);
}
#if LILT_FILE_CLASSIC
static const char *live_style(unsigned id,const char *name);
#endif
static JSValue resolved_value(JSContext *c,int id,const char *name){
    if(!name||!*name||strlen(name)>128)return JS_NewString(c,"");
#if LILT_FILE_CLASSIC
    const char *updated=live_style((unsigned)id,name);
    if(updated)return JS_NewString(c,updated);
#endif
    if(!resolved_exists(id))return JS_NewString(c,"");
    const ScriptBox *box=&page.nodes[id].box;
    const ScriptStyle *s=&box->resolved;const float *v=s->values;
    /* Enum indices are validated against the wire format before delivery. */
    static const char *const display[ST_END]={"","none","block","inline","inline-block","list-item","flex",
        "inline-flex","contents","table","table-column-group","table-column","table-row-group","table-row",
        "table-cell","table-caption","inline-table","flow-root"};
    static const char *const pos[]={"static","relative","absolute","fixed"};
    static const char *const overflow[]={"visible","hidden","auto","scroll","clip"};
    static const char *const transform[]={"none","uppercase","lowercase","capitalize"};
    static const char *const lengths[]={
        "margin-top","margin-right","margin-bottom","margin-left",
        "padding-top","padding-right","padding-bottom","padding-left",
        "border-top-width","border-right-width","border-bottom-width","border-left-width"
    };
    unsigned bits=s->bits;
    #define IS_CSS(prop) (!strcasecmp(name,prop))
    if(IS_CSS("color"))return resolved_color(c,s->color);
    if(IS_CSS("background-color"))return resolved_color(c,s->bg);
    if(IS_CSS("display"))return JS_NewString(c,display[s->display]);
    if(IS_CSS("position"))return JS_NewString(c,pos[s->position]);
    if(IS_CSS("visibility"))return JS_NewString(c,bits&ST_INVISIBLE?"hidden":"visible");
    if(IS_CSS("opacity")){
        char text[32];snprintf(text,sizeof text,"%.7g",v[VAL_OPACITY]==0?0:v[VAL_OPACITY]);
        return JS_NewString(c,text);
    }
    if(IS_CSS("width")||IS_CSS("height")){
        int w=IS_CSS("width");double size=v[w?VAL_WIDTH:VAL_HEIGHT];
        if(box->present)size=bits&ST_BORDER_BOX?(w?box->w:box->h):(w?box->iw:box->ih);
        return size<0?JS_NewString(c,"auto"):resolved_pixels(c,size);
    }
    if(IS_CSS("box-sizing"))return JS_NewString(c,bits&ST_BORDER_BOX?"border-box":"content-box");
    if(IS_CSS("overflow")||IS_CSS("overflow-x")||IS_CSS("overflow-y"))
        return JS_NewString(c,overflow[s->overflow]);
    if(IS_CSS("left"))return bits&ST_LEFT?resolved_pixels(c,v[VAL_LEFT]):JS_NewString(c,"auto");
    if(IS_CSS("top"))return bits&ST_TOP?resolved_pixels(c,v[VAL_TOP]):JS_NewString(c,"auto");
    if(IS_CSS("font-size"))return resolved_pixels(c,v[VAL_FONT]);
    if(IS_CSS("font-style"))return JS_NewString(c,bits&ST_ITALIC?"italic":"normal");
    if(IS_CSS("font-weight"))return JS_NewString(c,bits&ST_BOLD?"700":"400");
    if(IS_CSS("line-height"))return bits&ST_LINE?resolved_pixels(c,v[VAL_LINE]):JS_NewString(c,"normal");
    if(IS_CSS("letter-spacing"))return v[VAL_SPACING]?resolved_pixels(c,v[VAL_SPACING]):JS_NewString(c,"normal");
    if(IS_CSS("text-align"))return JS_NewString(c,bits&ST_CENTER?"center":"start");
    if(IS_CSS("text-transform"))return JS_NewString(c,transform[s->transform]);
    if(IS_CSS("text-decoration-line"))return JS_NewString(c,bits&ST_UNDERLINE?"underline":"none");
    if(IS_CSS("text-indent"))return resolved_pixels(c,v[VAL_INDENT]);
    if(IS_CSS("writing-mode"))return JS_NewString(c,bits&ST_VERTICAL?
        (bits&ST_VERTICAL_LTR?"vertical-lr":"vertical-rl"):"horizontal-tb");
    if(IS_CSS("white-space"))return JS_NewString(c,bits&ST_PRE?"pre":bits&ST_NOWRAP?"nowrap":"normal");
    if(IS_CSS("margin"))return resolved_edges(c,v+VAL_MARGIN);
    if(IS_CSS("padding"))return resolved_edges(c,v+VAL_PADDING);
    if(IS_CSS("border-width"))return resolved_edges(c,v+VAL_BORDER);
    if(IS_CSS("border-radius")||IS_CSS("border-top-right-radius")||IS_CSS("border-top-left-radius")||
       IS_CSS("border-bottom-right-radius")||IS_CSS("border-bottom-left-radius"))
        return resolved_pixels(c,v[VAL_RADIUS]);
    for(int i=0;i<12;i++)if(IS_CSS(lengths[i]))return resolved_pixels(c,v[VAL_MARGIN+i]);
    #undef IS_CSS
    return JS_NewString(c,"");
}
static JSValue computed_declaration(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)self;(void)mode;
    int id=argc?node_id(args[0]):-1;
    if(id<0||node_kind(page.nodes[id].name)!=1)return JS_ThrowTypeError(c,"Expected an element");
    if(argc>1&&!JS_IsNull(args[1])&&!JS_IsUndefined(args[1])){
        size_t len=0;const char *pseudo=JS_ToCStringLen(c,&len,args[1]);
        if(!pseudo)return JS_EXCEPTION;
        int forbidden=!strncasecmp(pseudo,"::part(",7)||!strncasecmp(pseudo,"::slotted(",10);
        JS_FreeCString(c,pseudo);
        if(forbidden)return JS_ThrowTypeError(c,"Unsupported scoped pseudo-element");
        if(len)id=NODES;
    }
    JSValue o=JS_NewObjectProto(c,style_proto);
    if(JS_IsException(o))return o;
    JSValueConst pair[]={o,JS_NewInt32(c,id)};
    JSValue r=JS_Call(c,style_set,style_slots,2,pair);
    JS_FreeValue(c,pair[1]);
    if(JS_IsException(r)){JS_FreeValue(c,o);return JS_EXCEPTION;}
    JS_FreeValue(c,r);
    geometry_read=1;
    if(resolved_exists(id))for(unsigned i=0;i<RESOLVED_TOTAL;i++){
        if(JS_DefinePropertyValueUint32(c,o,i,JS_NewString(c,resolved_props[i]),JS_PROP_ENUMERABLE)<0){
            JS_FreeValue(c,o);return JS_EXCEPTION;
        }
    }
    return o;
}
#endif
