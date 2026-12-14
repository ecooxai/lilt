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
        {"textDecoration","text-decoration"},{"verticalAlign","vertical-align"},{"whiteSpace","white-space"}
    };
static JSValue style_proto;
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
enum { CSS_GET, CSS_SET, CSS_REMOVE, CSS_PRIORITY };
static JSValue declaration(JSContext *c,JSValueConst self,const char *name,int op,const char *value,const char *priority){
    char raw[INLINE_CSS]={0},out[INLINE_CSS]={0};
    if(property(c,self,"cssText",raw,sizeof raw)<0)return JS_ThrowRangeError(c,"Invalid inline style");
    const char *read="";
    if(!name||!*name||strlen(name)>128||strspn(name,"0123456789_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-")!=strlen(name))
        return op==CSS_SET?JS_UNDEFINED:JS_NewString(c,"");
    if(op==CSS_SET&&value&&*value&&priority&&*priority&&strcasecmp(priority,"important"))return JS_UNDEFINED;
    int important=0;
    for(char *p=raw;*p;){
        char *end=declaration_end(p),*next=end;
        if(*end){*end=0;next=end+1;}
        char *colon=strchr(p,':');
        if(colon){
            *colon=0;
            char *k=strip_css(p),*v=strip_css(colon+1);
            if(!strncmp(name,"--",2)?!strcmp(k,name):!strcasecmp(k,name)){
                char *bang=strrchr(v,'!');
                int high=bang&&!strcasecmp(strip_css(bang+1),"important");
                if(high)*bang=0;
                if(high||!important){read=strip_css(v);important=high;}
            }else if((op==CSS_SET||op==CSS_REMOVE)&&*k&&*v&&add_css_text(out,k,v,"")<0)
                return JS_ThrowRangeError(c,"Inline style too long");
        }
        p=next;
    }
    if(op==CSS_GET)return JS_NewString(c,read);
    if(op==CSS_PRIORITY)return JS_NewString(c,important?"important":"");
    if(op==CSS_SET&&value&&*value){
        if(strpbrk(value,"{}")||*declaration_end((char *)value))return JS_UNDEFINED;
        if(add_css_text(out,name,value,priority&&*priority?" !important":"")<0)
            return JS_ThrowRangeError(c,"Inline style too long");
    }
    if(JS_SetPropertyStr(c,self,"cssText",JS_NewString(c,out))<0)return JS_EXCEPTION;
    return op==CSS_REMOVE?JS_NewString(c,read):JS_UNDEFINED;
}
static JSValue style_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    if(argc<(op==CSS_SET?2:1))return JS_ThrowTypeError(c,"Expected a CSS name and value");
    const char *name=JS_ToCString(c,argv[0]);
    if(!name)return JS_EXCEPTION;
    const char *value=op==CSS_SET&&!JS_IsNull(argv[1])?JS_ToCString(c,argv[1]):"";
    int priority_arg=op==CSS_SET&&argc>2&&!JS_IsNull(argv[2]);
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
static int style_prototype(JSContext *c){
    style_proto=JS_NewObject(c);if(JS_IsException(style_proto))return -1;
    method(c,style_proto,"setProperty",style_call,2,CSS_SET);
    method(c,style_proto,"getPropertyValue",style_call,1,CSS_GET);
    method(c,style_proto,"getPropertyPriority",style_call,1,CSS_PRIORITY);
    method(c,style_proto,"removeProperty",style_call,1,CSS_REMOVE);
    for(size_t i=0;i<sizeof names/sizeof names[0];i++){
        JSAtom key=JS_NewAtom(c,names[i][0]);
        int ok=JS_DefinePropertyGetSet(c,style_proto,key,
            JS_NewCFunctionMagic(c,style_property,names[i][0],0,JS_CFUNC_generic_magic,(int)i*2),
            JS_NewCFunctionMagic(c,style_property,names[i][0],1,JS_CFUNC_generic_magic,(int)i*2+1),
            JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,key);if(ok<0)return -1;
    }
    return 0;
}
