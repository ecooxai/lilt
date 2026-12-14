/* CSSStyleDeclaration subset. Shared prototype avoids per-node accessors.
 * The host still validates and applies a bounded string, not script pointers. */
#include <ctype.h>
static const char *names[][2]={
        {"color","color"},{"background","background"},{"backgroundColor","background-color"},
        {"fontSize","font-size"},{"display","display"},{"width","width"},{"height","height"},
        {"margin","margin"},{"padding","padding"},{"border","border"},{"fontWeight","font-weight"},
        {"marginTop","margin-top"},{"marginBottom","margin-bottom"},{"marginRight","margin-right"},{"marginLeft","margin-left"},
        {"paddingTop","padding-top"},{"paddingBottom","padding-bottom"},{"paddingRight","padding-right"},{"paddingLeft","padding-left"},
        {"minHeight","min-height"},{"maxHeight","max-height"},{"minWidth","min-width"},{"maxWidth","max-width"},
        {"position","position"},{"top","top"},{"left","left"},{"visibility","visibility"},{"outline","outline"},
        {"borderTop","border-top"},{"borderBottom","border-bottom"},{"borderLeft","border-left"},{"borderRight","border-right"},
        {"borderColor","border-color"},{"borderStyle","border-style"},{"borderWidth","border-width"},
        {"lineHeight","line-height"},{"textAlign","text-align"},{"overflow","overflow"},{"counterReset","counter-reset"},
        {"transform","transform"},{"perspective","perspective"},{"right","right"},{"bottom","bottom"},
        {"fontFamily","font-family"},{"fontStyle","font-style"},{"opacity","opacity"},{"cssFloat","float"},
        {"borderRadius","border-radius"},{"boxSizing","box-sizing"},{"content","content"},{"textTransform","text-transform"},{"textIndent","text-indent"},{"letterSpacing","letter-spacing"},
        {"textDecoration","text-decoration"},{"verticalAlign","vertical-align"},{"whiteSpace","white-space"},
        {"borderTopWidth","border-top-width"},{"borderBottomWidth","border-bottom-width"},
        {"borderLeftWidth","border-left-width"},{"borderRightWidth","border-right-width"},
        {"borderTopLeftRadius","border-top-left-radius"},{"borderTopRightRadius","border-top-right-radius"},
        {"borderBottomLeftRadius","border-bottom-left-radius"},{"borderBottomRightRadius","border-bottom-right-radius"},
        {"overflowX","overflow-x"},{"overflowY","overflow-y"},{"writingMode","writing-mode"},
        {"textDecorationLine","text-decoration-line"}
    };
static JSValue style_proto;
#include "dom_resolved.h"
static char *strip_css(char *p){
    while(*p&&isspace((unsigned char)*p))p++;
    char *end=p+strlen(p);
    while(end>p&&isspace((unsigned char)end[-1]))*--end=0;
    return p;
}
static char *declaration_end(char *p){
    int quote=0,depth=0;
    for(;*p;p++){
        if(*p=='\\'&&p[1]){p++;continue;}
        if(quote){if(*p==quote)quote=0;continue;}
        if(*p=='"'||*p=='\'')quote=*p;
        else if(*p=='(')depth++;
        else if(*p==')'&&depth)depth--;
        else if(!depth&&*p==';')break;
    }
    return p;
}
static int add_css_text(char *out,const char *k,const char *v,const char *priority){
    size_t used=strlen(out);
    int added=snprintf(out+used,INLINE_CSS-used,"%s%s: %s%s;",used?" ":"",k,v,priority);
    return added<0||(size_t)added>=INLINE_CSS-used?-1:0;
}
#include "dom_declarations.h"
#include "dom_live_style.h"
enum { CSS_GET, CSS_SET, CSS_REMOVE, CSS_PRIORITY };
static JSValue declaration(JSContext *c,JSValueConst self,const char *name,int op,const char *value,const char *priority){
    int id=style_handle(c,self);
    if(id==-2)return JS_EXCEPTION;
    if(id>=0){
        if(op==CSS_SET||op==CSS_REMOVE)return readonly_style(c);
        return op==CSS_PRIORITY?JS_NewString(c,""):resolved_value(c,id,name);
    }
    char key[129];
    if(!name||!decl_key(key,name)||!decl_recognized(key))
        return op==CSS_SET?JS_UNDEFINED:JS_NewString(c,"");
    int owner=decl_owner(self);
    if(owner<0)return JS_ThrowTypeError(c,"Expected inline style");
    const char *raw=attr_value((unsigned)owner,"style");
    DeclBlock b;int high=0;
    if(decl_parse(&b,raw))return JS_ThrowRangeError(c,"Inline style budget exhausted");
    const DeclItem *prior=decl_find(&b,key);
    const char *const *group=decl_group(key);
    const char *read="";char shortval[INLINE_CSS];
    if(prior){read=prior->val;high=(int)prior->high;}
    else if(group){
        if(decl_short(&b,group,shortval,&high))read=shortval;
        else high=0;
    }
    if(op==CSS_GET)return JS_NewString(c,read);
    if(op==CSS_PRIORITY)return JS_NewString(c,high?"important":"");
    if(value&&strlen(value)>=INLINE_CSS)return JS_ThrowRangeError(c,"CSS value exceeds budget");
    char next[INLINE_CSS],normalized[64],out[INLINE_CSS];
    strcpy(next,value?value:"");
    char *v=strip_css(next);
    if(*v){
        if(priority&&*priority&&strcasecmp(priority,"important"))return JS_UNDEFINED;
        if(strpbrk(v,"{}")||*declaration_end(v)||!decl_prepare(key,&v,normalized))return JS_UNDEFINED;
    }
    unsigned count=b.count;
    if(decl_assign(&b,key,v,priority&&*priority,1))return JS_ThrowRangeError(c,"CSS property budget exhausted");
    if(!*v&&b.count==count)return op==CSS_REMOVE?JS_NewString(c,""):JS_UNDEFINED;
    if(decl_render(&b,out))return JS_ThrowRangeError(c,"CSS text budget exhausted");
    if(!raw||strcmp(raw,out)){
        DomAttr *a=attr_lookup((unsigned)owner,"","style");
        if(write_attr(c,(unsigned)owner,a,"","style",out))return JS_EXCEPTION;
    }
    return op==CSS_REMOVE?JS_NewString(c,read):JS_UNDEFINED;
}
static JSValue style_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    if(argc<(op==CSS_SET?2:1))return JS_ThrowTypeError(c,"Expected a CSS name and value");
    const char *name=JS_ToCString(c,argv[0]);
    if(!name)return JS_EXCEPTION;
    const char *value=op==CSS_SET&&!JS_IsNull(argv[1])?JS_ToCString(c,argv[1]):"";
    int priority_arg=op==CSS_SET&&argc>2&&!JS_IsNull(argv[2])&&!JS_IsUndefined(argv[2]);
    const char *priority=priority_arg?JS_ToCString(c,argv[2]):"";
    JSValue result=value&&priority?declaration(c,self,name,op,value,priority):JS_EXCEPTION;
    JS_FreeCString(c,name);
    if(op==CSS_SET&&!JS_IsNull(argv[1])&&value)JS_FreeCString(c,value);
    if(priority_arg&&priority)JS_FreeCString(c,priority);
    return result;
}
static JSValue style_property(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;
    const char *key=names[mode/2][1];
    if(!(mode&1))return declaration(c,self,key,CSS_GET,"","");
    if(!argc||JS_IsNull(argv[0]))return declaration(c,self,key,CSS_SET,"","");
    const char *value=JS_ToCString(c,argv[0]);
    if(!value)return JS_EXCEPTION;
    JSValue rv=declaration(c,self,key,CSS_SET,value,"");
    JS_FreeCString(c,value);return rv;
}
static JSValue style_index(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int id=style_handle(c,self);
    if(id==-2)return JS_EXCEPTION;
    if(mode>=2)return mode==2?JS_NewString(c,""):readonly_style(c);
    int32_t index=-1;
    if(mode){
        if(!argc)return JS_ThrowTypeError(c,"Expected a CSS property index");
        if(JS_ToInt32(c,&index,args[0])<0)return JS_EXCEPTION;
    }
    if(id>=0){
        int count=resolved_exists(id)?RESOLVED_TOTAL:0;
        if(mode)return JS_NewString(c,index>=0&&index<count?resolved_props[index]:"");
        return JS_NewInt32(c,count);
    }
    int owner=decl_owner(self);
    if(owner<0)return JS_ThrowTypeError(c,"Expected inline style");
    DeclBlock b;
    if(decl_parse(&b,attr_value((unsigned)owner,"style")))return JS_ThrowRangeError(c,"Invalid inline style");
    if(mode)return JS_NewString(c,index>=0&&(unsigned)index<b.count?b.row[index].key:"");
    return JS_NewInt32(c,(int32_t)b.count);
}
static int style_prototype(JSContext *c,JSValue global){
    JSValue weak=JS_GetPropertyStr(c,global,"WeakMap");
    style_slots=JS_CallConstructor(c,weak,0,NULL);JS_FreeValue(c,weak);
    if(JS_IsException(style_slots))return -1;
    style_get=JS_GetPropertyStr(c,style_slots,"get");style_set=JS_GetPropertyStr(c,style_slots,"set");
    if(!JS_IsFunction(c,style_get)||!JS_IsFunction(c,style_set))return -1;
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    JSValue obj=JS_GetPropertyStr(c,global,"Object"),base=JS_GetPropertyStr(c,obj,"prototype");
    JS_FreeValue(c,obj);
    int failure=ce_interface(c,global,key,"CSSStyleDeclaration",&style_base,base,0)||
        ce_interface(c,global,key,"CSSStyleProperties",&style_proto,style_base,0);
    JS_FreeAtom(c,key);JS_FreeValue(c,base);
    if(failure)return -1;
    JSValue reflect=JS_GetPropertyStr(c,global,"Reflect");
    css_delete=JS_GetPropertyStr(c,reflect,"deleteProperty");JS_FreeValue(c,reflect);
    if(!JS_IsFunction(c,css_delete))return -1;
    JSValue array=JS_GetPropertyStr(c,params_array,"prototype");
    int rejected=JS_DefinePropertyValue(c,style_base,params_it,JS_GetProperty(c,array,params_it),
                                       JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE)<0;
    JS_FreeValue(c,array);if(rejected)return -1;
    method(c,global,"getComputedStyle",computed_declaration,1,0);
    method(c,style_base,"setProperty",style_call,2,CSS_SET);
    method(c,style_base,"getPropertyValue",style_call,1,CSS_GET);
    method(c,style_base,"getPropertyPriority",style_call,1,CSS_PRIORITY);
    method(c,style_base,"removeProperty",style_call,1,CSS_REMOVE);
    method(c,style_base,"item",style_index,1,1);
    if(shadow_property(c,style_base,"length",style_index,0,-1)||
       shadow_property(c,style_base,"cssText",style_index,2,3))return -1;
    for(size_t i=0;i<sizeof names/sizeof names[0];i++){
        JSValue get=JS_NewCFunctionMagic(c,style_property,names[i][0],0,JS_CFUNC_generic_magic,(int)i*2);
        JSValue set=JS_NewCFunctionMagic(c,style_property,names[i][0],1,JS_CFUNC_generic_magic,(int)i*2+1);
        int failed=JS_IsException(get)||JS_IsException(set);
        int alias=strcmp(names[i][0],names[i][1])!=0;
        for(int n=0;n<=alias&&!failed;n++){
            JSAtom attr=JS_NewAtom(c,names[i][n]);
            failed=JS_DefinePropertyGetSet(c,style_proto,attr,JS_DupValue(c,get),JS_DupValue(c,set),
                JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE)<0;
            JS_FreeAtom(c,attr);
        }
        JS_FreeValue(c,get);JS_FreeValue(c,set);
        if(failed)return -1;
    }
    return 0;
}
static void style_end(JSContext *c){
    JS_FreeValue(c,css_delete);
    JS_FreeValue(c,style_proto);JS_FreeValue(c,style_base);
    JS_FreeValue(c,style_get);JS_FreeValue(c,style_set);JS_FreeValue(c,style_slots);
}
