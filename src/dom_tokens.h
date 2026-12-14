#ifndef LILT_DOM_TOKENS_H
#define LILT_DOM_TOKENS_H
/* A live DOMTokenList over a bounded className, backed by a shared prototype.
 * Array iteration reads current length/indexes; the raw attribute remains
 * unnormalized until the class list itself is mutated. */
enum { MAX_TOKENS=128 };
typedef struct { char raw[256]; const char *items[MAX_TOKENS]; int count; } Tokens;
static JSValue token_proto,token_lists[NODES];
static int token_read(JSContext *c,JSValueConst self,Tokens *tokens){
    unsigned i=0;
    while(i<page.count&&!identical(self,token_lists[i]))i++;
    if(i==page.count){JS_ThrowTypeError(c,"Not a DOMTokenList");return -1;}
    if(property(c,elements[i],"className",tokens->raw,sizeof tokens->raw)<0){
        JS_ThrowRangeError(c,"Class attribute too long");return -1;
    }
    char *save=NULL;
    for(char *p=strtok_r(tokens->raw," \r\n\t\f",&save);p;p=strtok_r(NULL," \r\n\t\f",&save)){
        int j=0;
        while(j<tokens->count&&strcmp(tokens->items[j],p))j++;
        if(j==tokens->count&&j<MAX_TOKENS)tokens->items[tokens->count++]=p;
    }
    return (int)i;
}
static int token_find(Tokens *tokens,const char *s){
    for(int j=0;j<tokens->count;j++)if(!strcmp(tokens->items[j],s))return j;
    return -1;
}
static JSValue token_access(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    Tokens t={0};int i=token_read(c,self,&t);if(i<0)return JS_EXCEPTION;
    if(mode>=0)return mode<t.count?JS_NewString(c,t.items[mode]):JS_UNDEFINED;
    if(mode==-1)return JS_NewInt32(c,t.count);
    if(mode==-2)return JS_GetPropertyStr(c,elements[i],"className");
    if(mode==-3){
        if(argc<1)return JS_ThrowTypeError(c,"Missing value");
        JSValue s=JS_ToString(c,argv[0]);if(JS_IsException(s))return JS_EXCEPTION;
        return JS_SetPropertyStr(c,elements[i],"className",s)<0?JS_EXCEPTION:JS_UNDEFINED;
    }
    if(mode==-4){
        if(!argc)return JS_ThrowTypeError(c,"Missing token index");
        uint32_t k;if(JS_ToUint32(c,&k,argv[0])<0)return JS_EXCEPTION;
        return k<(uint32_t)t.count?JS_NewString(c,t.items[k]):JS_NULL;
    }
    return JS_ThrowTypeError(c,"No predefined vocabulary");
}
static JSValue token_mutate(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    if((mode>=2&&!argc)||(mode==4&&argc<2))return JS_ThrowTypeError(c,"Missing token");
    if(argc>MAX_TOKENS)return JS_ThrowRangeError(c,"Too many tokens");
    int count=mode<2?argc:mode==4?2:1;
    const char *strings[MAX_TOKENS]={0};
    JSValue ret=JS_UNDEFINED;
    for(int i=0;i<count;i++){
        const char *value=strings[i]=JS_ToCString(c,argv[i]);
        if(!value){ret=JS_EXCEPTION;goto done;}
        if(mode!=2&&!*value){ret=throw_dom(c,"SyntaxError","An empty token is not allowed");goto done;}
        if(mode!=2&&strpbrk(value," \t\n\f\r")){ret=throw_dom(c,"InvalidCharacterError","Whitespace in token");goto done;}
    }
    Tokens t={0};int id=token_read(c,self,&t);
    if(id<0){ret=JS_EXCEPTION;goto done;}
    int first=count?token_find(&t,strings[0]):-1;
    if(mode==2){ret=JS_NewBool(c,first>=0);goto done;}
    if(mode==3){
        int add=argc>1&&!JS_IsUndefined(argv[1])?JS_ToBool(c,argv[1]):first<0;
        ret=JS_NewBool(c,add);
        if((first>=0)==add)goto done;
        mode=add?0:1;
    }
    if(mode==4){
        if(first<0){ret=JS_FALSE;goto done;}
        int next=token_find(&t,strings[1]);
        if(next<0)t.items[first]=strings[1];
        else if(first!=next){
            t.items[first]=strings[1];
            int drop=first<next?next:first;
            for(int j=drop+1;j<t.count;j++)t.items[j-1]=t.items[j];
            t.count--;
        }
        ret=JS_TRUE;
    }else for(int k=0;k<count;k++){
        int pos=token_find(&t,strings[k]);
        if(mode==0&&pos<0){
            if(t.count>=MAX_TOKENS){ret=JS_ThrowRangeError(c,"Too many tokens");goto done;}
            t.items[t.count++]=strings[k];
        }
        if(mode==1&&pos>=0){
            for(int j=pos+1;j<t.count;j++)t.items[j-1]=t.items[j];
            t.count--;
        }
    }
    char joined[256];size_t len=0;
    for(int i=0;i<t.count;i++){
        size_t n=strlen(t.items[i]);
        if(len+n+(i>0)>=sizeof joined){ret=JS_ThrowRangeError(c,"Class attribute too long");goto done;}
        if(i)joined[len++]=' ';
        memcpy(joined+len,t.items[i],n);len+=n;
    }
    joined[len]=0;
    if(JS_SetPropertyStr(c,elements[id],"className",JS_NewStringLen(c,joined,len))<0)ret=JS_EXCEPTION;
done:
    for(int i=0;i<count;i++)if(strings[i])JS_FreeCString(c,strings[i]);
    return ret;
}
static JSValue no_tokens_ctor(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)self;(void)argc;(void)args;(void)mode;
    return JS_ThrowTypeError(c,"DOMTokenList is not directly constructible");
}
static int tokens_start(JSContext *c,JSValue global){
    token_proto=JS_NewObject(c);
    JSValue cls=JS_NewCFunctionMagic(c,no_tokens_ctor,"DOMTokenList",0,JS_CFUNC_constructor_magic,0);
    if(JS_IsException(cls)||JS_SetConstructor(c,cls,token_proto)<0){JS_FreeValue(c,cls);return -1;}
    JS_SetPropertyStr(c,global,"DOMTokenList",cls);
    const char *methods[]={"add","remove","contains","toggle","replace"};
    for(int i=0;i<5;i++)method(c,token_proto,methods[i],token_mutate,i<2?0:i==4?2:1,i);
    method(c,token_proto,"item",token_access,1,-4);method(c,token_proto,"supports",token_access,1,-5);
    method(c,token_proto,"toString",token_access,0,-2);
    for(int i=-2;i<MAX_TOKENS;i++){
        JSAtom key=i<0?JS_NewAtom(c,i==-1?"length":"value"):JS_NewAtomUInt32(c,(unsigned)i);
        JS_DefinePropertyGetSet(c,token_proto,key,
            JS_NewCFunctionMagic(c,token_access,"get",0,JS_CFUNC_generic_magic,i),
            i==-2?JS_NewCFunctionMagic(c,token_access,"set",1,JS_CFUNC_generic_magic,-3):JS_UNDEFINED,
            i<0?JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE:0);
        JS_FreeAtom(c,key);
    }
    JSValue array=JS_GetPropertyStr(c,global,"Array"),proto=JS_GetPropertyStr(c,array,"prototype");
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),it=JS_GetPropertyStr(c,sym,"iterator");
    JSValue tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key_it=JS_ValueToAtom(c,it),key_tag=JS_ValueToAtom(c,tag);
    const char *keys[]={"keys","values","entries","forEach"};
    for(int i=0;i<4;i++)JS_SetPropertyStr(c,token_proto,keys[i],JS_GetPropertyStr(c,proto,keys[i]));
    JS_DefinePropertyValue(c,token_proto,key_it,JS_GetProperty(c,proto,key_it),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    JS_DefinePropertyValue(c,token_proto,key_tag,JS_NewString(c,"DOMTokenList"),JS_PROP_CONFIGURABLE);
    JS_FreeAtom(c,key_it);JS_FreeAtom(c,key_tag);
    JS_FreeValue(c,tag);JS_FreeValue(c,it);JS_FreeValue(c,sym);JS_FreeValue(c,proto);JS_FreeValue(c,array);
    return 0;
}
#endif
