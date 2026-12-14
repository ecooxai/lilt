#ifndef LILT_ENCODING_H
#define LILT_ENCODING_H
/* Encoding Standard: UTF-8/16, Big5, Windows-1252 and x-user-defined. Labels
 * and incomplete chunks are handled per realm; input can never open a
 * system converter or load arbitrary tables on the worker. */
#include "data/big5.h"
enum { WEB_UTF8, WEB_UTF16LE, WEB_UTF16BE, WEB_WESTERN, WEB_PUA, WEB_BIG5 };
static const char *codec_labels[]={"utf-8","utf-16le","utf-16be","windows-1252","x-user-defined","big5"};
typedef struct {int decode,encoding,fatal,ignore_bom,seen;unsigned pending;uint8_t partial[4];} WebCodec;
static JSClassID codec_class,uint8_class,ab_class,view_class;
static JSValue intrinsic_u8,view_accessors[3];
static int encoding_label(JSContext *c,JSValueConst input){
    /* Only U+0009, U+000A, U+000C, U+000D and U+0020 are ASCII whitespace. */
    size_t n=0;const char *s=JS_ToCStringLen(c,&n,input);if(!s)return -1;
    size_t lo=0,hi=n;
    while(lo<hi&&s[lo]&&strchr("\t\n\f\r ",s[lo]))lo++;
    while(hi>lo&&s[hi-1]&&strchr("\t\n\f\r ",s[hi-1]))hi--;
    int enc=-1;
    if(hi>lo&&hi-lo<40&&!memchr(s+lo,0,hi-lo)){
        char label[40];size_t j=0;
        for(size_t i=lo;i<hi;i++)label[j++]=g_ascii_tolower(s[i]);
        label[j]='\0';
        static const struct {int encoding;const char *name;} labels[]={
            {WEB_UTF8,"utf-8"},{WEB_UTF8,"utf8"},{WEB_UTF8,"unicode-1-1-utf-8"},
            {WEB_UTF8,"unicode11utf8"},{WEB_UTF8,"unicode20utf8"},{WEB_UTF8,"x-unicode20utf8"},
            {WEB_UTF16BE,"unicodefffe"},{WEB_UTF16BE,"utf-16be"},
            {WEB_UTF16LE,"csunicode"},{WEB_UTF16LE,"iso-10646-ucs-2"},{WEB_UTF16LE,"ucs-2"},
            {WEB_UTF16LE,"unicode"},{WEB_UTF16LE,"unicodefeff"},{WEB_UTF16LE,"utf-16"},{WEB_UTF16LE,"utf-16le"},
            {WEB_BIG5,"big5"},{WEB_BIG5,"big5-hkscs"},{WEB_BIG5,"cn-big5"},
            {WEB_BIG5,"csbig5"},{WEB_BIG5,"x-x-big5"},{WEB_PUA,"x-user-defined"},
            {WEB_WESTERN,"ansi_x3.4-1968"},{WEB_WESTERN,"ascii"},{WEB_WESTERN,"cp1252"},
            {WEB_WESTERN,"cp819"},{WEB_WESTERN,"csisolatin1"},{WEB_WESTERN,"ibm819"},
            {WEB_WESTERN,"iso-8859-1"},{WEB_WESTERN,"iso-ir-100"},{WEB_WESTERN,"iso8859-1"},
            {WEB_WESTERN,"iso88591"},{WEB_WESTERN,"iso_8859-1"},{WEB_WESTERN,"iso_8859-1:1987"},
            {WEB_WESTERN,"l1"},{WEB_WESTERN,"latin1"},{WEB_WESTERN,"us-ascii"},
            {WEB_WESTERN,"windows-1252"},{WEB_WESTERN,"x-cp1252"}
        };
        for(size_t i=0;i<G_N_ELEMENTS(labels);i++)if(!strcmp(label,labels[i].name)){enc=labels[i].encoding;break;}
    }
    JS_FreeCString(c,s);
    if(enc<0)JS_ThrowRangeError(c,"Unsupported encoding label");
    return enc;
}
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
    int fatal=0,ignore=0,encoding=WEB_UTF8;
    if(decoder&&argc>0&&!JS_IsUndefined(argv[0])){
        encoding=encoding_label(c,argv[0]);
        if(encoding<0)return JS_EXCEPTION;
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
    d->decode=decoder;d->encoding=encoding;d->fatal=fatal;d->ignore_bom=ignore;JS_SetOpaque(obj,d);return obj;
}
static JSValue codec_get(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;
    WebCodec *d=JS_GetOpaque2(c,self,codec_class);if(!d)return JS_EXCEPTION;
    if(!key)return JS_NewString(c,codec_labels[d->encoding]);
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
/* Use cached intrinsic DataView getters, never mutable page properties.
 * TypedArray returns its own bounds directly through QuickJS. */
static JSValue codec_view(JSContext *c,JSValueConst view,size_t *off,size_t *length,size_t *step){
    if(JS_GetClassID(view)!=view_class)return JS_GetTypedArrayBuffer(c,view,off,length,step);
    uint64_t v[2]={0};
    for(int i=0;i<2;i++){
        JSValue val=JS_Call(c,view_accessors[1+i],view,0,NULL);
        if(JS_IsException(val))return JS_EXCEPTION;
        int rc=JS_ToIndex(c,&v[i],val);JS_FreeValue(c,val);
        if(rc<0)return JS_EXCEPTION;
        if(v[i]>SIZE_MAX)return JS_ThrowTypeError(c,"Invalid DataView extent");
    }
    *off=(size_t)v[0];*length=(size_t)v[1];*step=1;
    return JS_Call(c,view_accessors[0],view,0,NULL);
}
static unsigned read_word(const uint8_t *bytes,int be){
    return be?(bytes[0]<<8)|bytes[1]:(bytes[1]<<8)|bytes[0];
}
static JSValue text_legacy(JSContext *c,WebCodec *d,const uint8_t *bytes,size_t count,int stream){
    static const unsigned western[32]={
        0x20ac,0x81,0x201a,0x192,0x201e,0x2026,0x2020,0x2021,
        0x2c6,0x2030,0x160,0x2039,0x152,0x8d,0x17d,0x8f,
        0x90,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
        0x2dc,0x2122,0x161,0x203a,0x153,0x9d,0x17e,0x178};
    /* Input is bounded by QUERY_LIMIT. Three bytes per input byte cover
     * single-byte encodings, U+FFFD and complete UTF-16 surrogate pairs. */
    char *text=js_malloc(c,count*3+4);if(!text)return JS_EXCEPTION;
    size_t len=0,pos=0;int be=d->encoding==WEB_UTF16BE;
    while(pos<count){
        unsigned code=bytes[pos];int bad=0;
        if(d->encoding==WEB_WESTERN){
            if(code>=128&&code<160)code=western[code-128];
            pos++;
        }else if(d->encoding==WEB_PUA){
            if(code>=128)code+=0xf700;
            pos++;
        }else if(d->encoding==WEB_BIG5){
            /* WHATWG Encoding §11.1.1, index and four two-scalar mappings.
             * An invalid trailing ASCII byte starts the next character. */
            if(code<=0x7f)pos++;
            else if(code==0x80||code==0xff){bad=1;pos++;}
            else if(count-pos<2){if(stream)break;bad=1;pos++;}
            else{
                unsigned trail=bytes[pos+1],pointer=0;
                if((trail>=0x40&&trail<=0x7e)||(trail>=0xa1&&trail<=0xfe))
                    pointer=(code-0x81)*157+trail-(trail<0x7f?0x40:0x62);
                if(pointer==1133||pointer==1135||pointer==1164||pointer==1166){
                    len+=(size_t)g_unichar_to_utf8(pointer<1164?0xca:0xea,text+len);
                    code=pointer==1133||pointer==1164?0x304:0x30c;
                }else code=big5_index[pointer];
                bad=code==0;
                pos+=bad&&trail<0x80?1:2;
            }
        }else if(count-pos<2){
            if(stream)break;
            bad=1;pos=count;
        }else{
            code=read_word(bytes+pos,be);
            if(code>=0xd800&&code<=0xdbff){
                if(count-pos<4){
                    /* An incomplete pair at EOF is one decoding error,
                     * including any trailing byte of the next word. */
                    if(stream)break;
                    bad=1;pos=count;
                }else{
                    unsigned next=read_word(bytes+pos+2,be);pos+=2;
                    if(next>=0xdc00&&next<=0xdfff){
                        code=0x10000+((code-0xd800)<<10)+(next-0xdc00);pos+=2;
                    }else bad=1; /* Reprocess the non-trail next iteration. */
                }
            }else{
                if(code>=0xdc00&&code<=0xdfff)bad=1;
                pos+=2;
            }
        }
        if(bad&&d->fatal){
            js_free(c,text);d->seen=0;d->pending=0;
            return JS_ThrowTypeError(c,"Invalid %s",codec_labels[d->encoding]);
        }
        if(bad)code=0xfffd;
        if(d->seen||d->ignore_bom||code!=0xfeff)len+=(size_t)g_unichar_to_utf8(code,text+len);
        d->seen=1;
    }
    d->pending=(unsigned)(count-pos);
    if(d->pending)memcpy(d->partial,bytes+pos,d->pending);
    if(!stream)d->seen=0;
    JSValue out=JS_NewStringLen(c,text,len);js_free(c,text);return out;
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
        buffer=raw?JS_DupValue(c,argv[0]):codec_view(c,argv[0],&ofs,&len,&step);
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
    if(d->encoding!=WEB_UTF8){
        JSValue result=text_legacy(c,d,bytes,count,stream);js_free(c,bytes);return result;
    }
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
static int view_begin(JSContext *c,JSValueConst global,JSValueConst buffer){
    JSValue ctor=JS_GetPropertyStr(c,global,"DataView");
    if(JS_IsException(ctor))return -1;
    JSValue instance=JS_CallConstructor(c,ctor,1,&buffer);
    if(JS_IsException(instance)){JS_FreeValue(c,ctor);return -1;}
    view_class=JS_GetClassID(instance);JS_FreeValue(c,instance);
    JSValue proto=JS_GetPropertyStr(c,ctor,"prototype");JS_FreeValue(c,ctor);
    if(JS_IsException(proto))return -1;
    const char *keys[]={"buffer","byteOffset","byteLength"};
    int rc=0;
    for(int i=0;i<3;i++){
        JSPropertyDescriptor desc;
        JSAtom key=JS_NewAtom(c,keys[i]);
        int ok=JS_GetOwnProperty(c,&desc,proto,key);JS_FreeAtom(c,key);
        if(ok!=1){rc=-1;break;}
        JS_FreeValue(c,desc.value);JS_FreeValue(c,desc.setter);
        view_accessors[i]=desc.getter;
        if(!JS_IsFunction(c,desc.getter)){rc=-1;break;}
    }
    JS_FreeValue(c,proto);return rc;
}
static void codecs_end(JSContext *c){
    JS_FreeValue(c,intrinsic_u8);
    for(int i=0;i<3;i++)JS_FreeValue(c,view_accessors[i]);
}
static int codecs_begin(JSContext *c,JSValueConst global){
    JSValue b=JS_NewArrayBufferCopy(c,(const uint8_t *)"a",1);
    if(JS_IsException(b))return -1;
    if(view_begin(c,global,b)<0){JS_FreeValue(c,b);return -1;}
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
