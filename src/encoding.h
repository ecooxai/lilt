#ifndef LILT_ENCODING_H
#define LILT_ENCODING_H
/* Encoding Standard, bounded UTF-8 tier. Input bytes are copied out of a
 * typed view before conversion. No external codecs or shared buffers. */
typedef struct {int decode,fatal,ignore_bom,seen;unsigned pending;uint8_t partial[4];} WebCodec;
static JSClassID codec_class,uint8_class,ab_class;
static JSValue intrinsic_u8;
static void codec_free(JSRuntime *rt,JSValue self){
    js_free_rt(rt,JS_GetOpaque(self,codec_class));
}
static int codec_option(JSContext *c,JSValueConst obj,const char *key){
    if(JS_IsNull(obj)||JS_IsUndefined(obj))return 0;
    if(!JS_IsObject(obj)){JS_ThrowTypeError(c,"Expected options");return -1;}
    JSValue val=JS_GetPropertyStr(c,obj,key);
    if(JS_IsException(val))return -1;
    int result=JS_ToBool(c,val);JS_FreeValue(c,val);return result;
}
static JSValue codec_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int decoder){
    int fatal=0,ignore=0;
    if(decoder&&argc>0&&!JS_IsUndefined(argv[0])){
        const char *s=JS_ToCString(c,argv[0]);if(!s)return JS_EXCEPTION;
        char *label=g_ascii_strdown(s,-1);JS_FreeCString(c,s);g_strstrip(label);
        int valid=!strcmp(label,"utf-8")||!strcmp(label,"utf8")||!strcmp(label,"unicode-1-1-utf-8")||
                  !strcmp(label,"unicode11utf8")||!strcmp(label,"unicode20utf8")||!strcmp(label,"x-unicode20utf8");
        g_free(label);
        if(!valid)return JS_ThrowRangeError(c,"Only UTF-8 is supported");
    }
    if(decoder&&argc>1){
        if((fatal=codec_option(c,argv[1],"fatal"))<0||(ignore=codec_option(c,argv[1],"ignoreBOM"))<0)return JS_EXCEPTION;
    }
    JSValue proto=JS_GetPropertyStr(c,target,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue obj=JS_NewObjectProtoClass(c,proto,codec_class);JS_FreeValue(c,proto);
    if(JS_IsException(obj))return obj;
    WebCodec *d=js_mallocz(c,sizeof *d);
    if(!d){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    d->decode=decoder;d->fatal=fatal;d->ignore_bom=ignore;JS_SetOpaque(obj,d);return obj;
}
static JSValue codec_get(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;
    WebCodec *d=JS_GetOpaque2(c,self,codec_class);if(!d)return JS_EXCEPTION;
    if(!key)return JS_NewString(c,"utf-8");
    if(!d->decode)return JS_ThrowTypeError(c,"Expected a TextDecoder");
    return JS_NewBool(c,key==1?d->fatal:d->ignore_bom);
}
static JSValue text_encode(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int into){
    WebCodec *d=JS_GetOpaque2(c,self,codec_class);if(!d)return JS_EXCEPTION;
    if(d->decode)return JS_ThrowTypeError(c,"Expected TextEncoder");
    if(into&&(argc<2||JS_GetClassID(argv[1])!=uint8_class))return JS_ThrowTypeError(c,"Expected Uint8Array");
    QueryText text={0};
    if((into||(argc&&!JS_IsUndefined(argv[0])))&&query_text(c,&text,argv[0]))return JS_EXCEPTION;
    if(!into){
        JSValue bytes=JS_NewArrayBufferCopy(c,(const uint8_t *)(text.p?text.p:""),text.n);js_free(c,text.p);
        if(JS_IsException(bytes))return JS_EXCEPTION;
        JSValue out=JS_CallConstructor(c,intrinsic_u8,1,&bytes);JS_FreeValue(c,bytes);return out;
    }
    size_t offset=0,length=0,step=0,n=0;
    JSValue buffer=JS_GetTypedArrayBuffer(c,argv[1],&offset,&length,&step);
    if(JS_IsException(buffer)){js_free(c,text.p);return JS_EXCEPTION;}
    uint8_t *p=JS_GetArrayBuffer(c,&n,buffer);
    if(!p||step!=1||offset>n||length>n-offset){
        js_free(c,text.p);JS_FreeValue(c,buffer);return JS_ThrowTypeError(c,"Invalid buffer");
    }
    unsigned consumed=0,written=0;
    while(written<text.n){
        unsigned lead=(unsigned char)text.p[written],count=lead<128?1:lead<224?2:lead<240?3:4;
        if(written+count>length)break;
        written+=count;consumed+=count==4?2:1;
    }
    if(written)memcpy(p+offset,text.p,written);
    js_free(c,text.p);JS_FreeValue(c,buffer);
    JSValue result=JS_NewObject(c);
    if(!JS_IsException(result)){
        JS_DefinePropertyValueStr(c,result,"read",JS_NewUint32(c,consumed),JS_PROP_C_W_E);
        JS_DefinePropertyValueStr(c,result,"written",JS_NewUint32(c,written),JS_PROP_C_W_E);
    }
    return result;
}
static unsigned text_partial(const uint8_t *p,size_t n){
    if(!n)return 0;
    size_t at=n-1;
    while(at&&n-at<4&&(p[at]&0xc0)==0x80)at--;
    unsigned a=p[at],len=a>=0xc2&&a<=0xdf?2:a>=0xe0&&a<=0xef?3:a>=0xf0&&a<=0xf4?4:0;
    if(!len||n-at>=len)return 0;
    if(n-at>1&&((a==0xe0&&p[at+1]<0xa0)||(a==0xed&&p[at+1]>0x9f)||
                 (a==0xf0&&p[at+1]<0x90)||(a==0xf4&&p[at+1]>0x8f)))return 0;
    return (unsigned)(n-at);
}
static JSValue text_decode(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)key;
    WebCodec *d=JS_GetOpaque2(c,self,codec_class);if(!d)return JS_EXCEPTION;
    if(!d->decode)return JS_ThrowTypeError(c,"Expected TextDecoder");
    int stream=argc>1?codec_option(c,argv[1],"stream"):0;
    if(stream<0)return JS_EXCEPTION;
    JSValue buffer=JS_UNDEFINED;
    size_t len=0,ofs=0,step=0,cap=0;uint8_t *p=NULL;
    if(argc&&!JS_IsUndefined(argv[0])){
        int raw=JS_GetClassID(argv[0])==ab_class;
        buffer=raw?JS_DupValue(c,argv[0]):JS_GetTypedArrayBuffer(c,argv[0],&ofs,&len,&step);
        if(JS_IsException(buffer))return JS_EXCEPTION;
        p=JS_GetArrayBuffer(c,&cap,buffer);
        if(raw)len=cap;
        if(!p||ofs>cap||len>cap-ofs){JS_FreeValue(c,buffer);return JS_ThrowTypeError(c,"Invalid bytes");}
    }
    if(len>QUERY_LIMIT-d->pending){JS_FreeValue(c,buffer);return JS_ThrowRangeError(c,"Text input too large");}
    size_t count=len+d->pending;
    uint8_t *bytes=js_malloc(c,count+1);if(!bytes){JS_FreeValue(c,buffer);return JS_EXCEPTION;}
    if(d->pending)memcpy(bytes,d->partial,d->pending);
    if(len)memcpy(bytes+d->pending,p+ofs,len);
    JS_FreeValue(c,buffer);
    d->pending=stream?text_partial(bytes,count):0;count-=d->pending;
    if(d->pending)memcpy(d->partial,bytes+count,d->pending);
    QueryText text={0};
    int failed=query_utf8(c,&text,(const char *)bytes,count,0);
    if(failed){js_free(c,bytes);d->pending=0;d->seen=0;return JS_EXCEPTION;}
    int invalid=d->fatal&&(text.n!=count||memcmp(text.p,bytes,count));
    js_free(c,bytes);
    size_t skip=!d->seen&&!d->ignore_bom&&text.n>=3&&!memcmp(text.p,"\xef\xbb\xbf",3)?3:0;
    d->seen=stream&&!invalid&&(d->seen||count!=0);
    if(invalid)d->pending=0;
    JSValue out=invalid?JS_ThrowTypeError(c,"Invalid UTF-8"):JS_NewStringLen(c,text.p+skip,text.n-skip);
    js_free(c,text.p);return out;
}
static int codecs_begin(JSContext *c,JSValueConst global){
    JSValue b=JS_NewArrayBufferCopy(c,(const uint8_t *)"a",1);
    if(JS_IsException(b))return -1;
    intrinsic_u8=JS_GetPropertyStr(c,global,"Uint8Array");
    JSValue a=JS_CallConstructor(c,intrinsic_u8,1,&b);
    if(JS_IsException(a)){JS_FreeValue(c,b);return -1;}
    uint8_class=JS_GetClassID(a);ab_class=JS_GetClassID(b);JS_FreeValue(c,b);JS_FreeValue(c,a);
    const JSClassDef def={.class_name="TextCodec",.finalizer=codec_free};
    JS_NewClassID(&codec_class);
    if(JS_NewClass(JS_GetRuntime(c),codec_class,&def))return -1;
    const char *keys[]={"encoding","fatal","ignoreBOM"};
    for(int i=0;i<2;i++){
        const char *name=i?"TextDecoder":"TextEncoder";
        JSValue p=JS_NewObject(c);
        JSValue cls=JS_NewCFunctionMagic(c,codec_new,name,0,JS_CFUNC_constructor_magic,i);
        if(JS_IsException(cls)||JS_SetConstructor(c,cls,p)<0){JS_FreeValue(c,p);JS_FreeValue(c,cls);return -1;}
        for(int k=0;k<(i?3:1);k++){
            JSAtom atom=JS_NewAtom(c,keys[k]);
            JS_DefinePropertyGetSet(c,p,atom,JS_NewCFunctionMagic(c,codec_get,"get",0,JS_CFUNC_generic_magic,k),
                JS_UNDEFINED,JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE);JS_FreeAtom(c,atom);
        }
        if(i)method(c,p,"decode",text_decode,0,0);
        else{method(c,p,"encode",text_encode,0,0);method(c,p,"encodeInto",text_encode,2,1);}
        JS_FreeValue(c,p);JS_SetPropertyStr(c,global,name,cls);
    }
    return 0;
}
#endif
