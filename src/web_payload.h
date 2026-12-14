#ifndef LILT_WEB_PAYLOAD_H
#define LILT_WEB_PAYLOAD_H
/* Bounded, immutable memory bodies shared between Blob, Response and cloned
 * readers. All storage is charged to the isolated QuickJS heap. */
typedef struct {unsigned refs;size_t len,cap;uint8_t data[];} Payload;
typedef struct {Payload *bytes;char *type;} WebBlob;
static JSClassID blob_class;
static JSValue intrinsic_is_view,form_constructor;
static Payload *payload_ref(Payload *b){if(b)b->refs++;return b;}
static void payload_drop(JSRuntime *rt,Payload *b){
    if(b&&!--b->refs)js_free_rt(rt,b);
}
static int payload_append(JSContext *c,Payload **slot,const void *bytes,size_t n){
    Payload *b=*slot;
    size_t len=b?b->len:0;
    if(n>QUERY_LIMIT-len){JS_ThrowRangeError(c,"Body exceeds the realm limit");return -1;}
    if(!b||len+n>b->cap){
        size_t cap=MAX(len+n,b?MIN(QUERY_LIMIT,b->cap*2):16);
        Payload *next=js_realloc(c,b,sizeof *b+cap+1);
        if(!next)return -1;
        *slot=b=next;b->refs=1;b->cap=cap;
    }
    if(n)memcpy(b->data+len,bytes,n);
    b->len=len+n;b->data[b->len]=0;return 0;
}
static int payload_value(JSContext *c,Payload **slot,JSValueConst obj,const char **mime){
    WebBlob *part=JS_GetOpaque(obj,blob_class);
    if(part){
        if(mime&&*part->type)*mime=part->type;
        return payload_append(c,slot,part->bytes->data,part->bytes->len);
    }
    int raw=JS_GetClassID(obj)==ab_class;
    JSValue is_view=JS_Call(c,intrinsic_is_view,JS_UNDEFINED,1,&obj);
    if(JS_IsException(is_view))return -1;
    int view=JS_ToBool(c,is_view);JS_FreeValue(c,is_view);
    if(raw||view){
        size_t offset=0,size=0,step=0,cap=0;
        JSValue ab=raw?JS_DupValue(c,obj):codec_view(c,obj,&offset,&size,&step);
        if(JS_IsException(ab))return -1;
        uint8_t *data=JS_GetArrayBuffer(c,&cap,ab);
        if(raw)size=cap;
        if(!data||offset>cap||size>cap-offset){
            JS_FreeValue(c,ab);JS_ThrowTypeError(c,"Invalid buffer source");return -1;
        }
        int rc=payload_append(c,slot,data+offset,size);
        JS_FreeValue(c,ab);return rc;
    }
    QueryText text={0};
    if(query_text(c,&text,obj))return -1;
    if(mime)*mime="text/plain;charset=UTF-8";
    int rc=payload_append(c,slot,text.p,text.n);js_free(c,text.p);return rc;
}
enum {READ_TEXT,READ_ARRAYBUFFER,READ_BYTES,READ_JSON,READ_BLOB,READ_FORM};
static JSValue payload_binary(JSContext *c,const uint8_t *data,size_t size,int array){
    JSValue ab=JS_NewArrayBufferCopy(c,data,size);
    if(!array||JS_IsException(ab))return ab;
    JSValue out=JS_CallConstructor(c,intrinsic_u8,1,&ab);JS_FreeValue(c,ab);return out;
}
static JSValue payload_read(JSContext *c,const Payload *b,int mode){
    const uint8_t *bytes=b?b->data:(const uint8_t*)"";
    size_t n=b?b->len:0;
    if(mode==READ_BYTES||mode==READ_ARRAYBUFFER)return payload_binary(c,bytes,n,mode==READ_BYTES);
    if(n>=3&&!memcmp(bytes,"\xef\xbb\xbf",3)){bytes+=3;n-=3;}
    QueryText text={0};
    if(query_utf8(c,&text,(const char *)bytes,n,0))return JS_EXCEPTION;
    JSValue value=mode==READ_JSON?JS_ParseJSON(c,text.p,text.n,"response.json"):query_string(c,text);
    js_free(c,text.p);return value;
}
static JSValue settled(JSContext *c,JSValue result){
    return JS_IsException(result)?media_promise(c,JS_GetException(c),1):media_promise(c,result,0);
}
static JSValue body_reject(JSContext *c,const char *message){
    JS_ThrowTypeError(c,"%s",message);
    return media_promise(c,JS_GetException(c),1);
}
static JSValue optional_property(JSContext *c,JSValueConst obj,const char *key){
    if(JS_IsUndefined(obj)||JS_IsNull(obj))return JS_UNDEFINED;
    if(!JS_IsObject(obj))return JS_ThrowTypeError(c,"Expected a dictionary");
    return JS_GetPropertyStr(c,obj,key);
}
static void blob_free(JSRuntime *rt,JSValue self){
    WebBlob *b=JS_GetOpaque(self,blob_class);
    if(b){payload_drop(rt,b->bytes);js_free_rt(rt,b->type);js_free_rt(rt,b);}
}
static JSValue blob_object(JSContext *c,JSValueConst proto,Payload *data,const char *type){
    JSValue obj=JS_IsUndefined(proto)?JS_NewObjectClass(c,blob_class):JS_NewObjectProtoClass(c,proto,blob_class);
    if(JS_IsException(obj))return JS_EXCEPTION;
    WebBlob *b=js_mallocz(c,sizeof *b);
    if(!b){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,b);b->bytes=payload_ref(data);
    if(!b->bytes&&payload_append(c,&b->bytes,NULL,0)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    b->type=js_strdup(c,type?type:"");
    if(!b->type){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    for(size_t i=0;b->type[i];i++){
        uint8_t ch=(uint8_t)b->type[i];
        if(ch<32||ch>126){b->type[0]=0;break;}
        b->type[i]=g_ascii_tolower(ch);
    }
    return obj;
}
static JSValue blob_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int magic){
    (void)magic;
    Payload *data=NULL;
    if(argc&&!JS_IsUndefined(argv[0])){
        if(!JS_IsObject(argv[0]))return JS_ThrowTypeError(c,"Expected an iterable");
        JSValue sym=JS_GetProperty(c,argv[0],params_it);
        if(JS_IsException(sym))return sym;
        int callable=JS_IsFunction(c,sym);JS_FreeValue(c,sym);
        if(!callable)return JS_ThrowTypeError(c,"Expected an iterable");
        unsigned n=0;JSValue parts=query_sequence(c,argv[0],&n);
        if(JS_IsException(parts))return parts;
        int failed=0;
        for(unsigned i=0;i<n&&!failed;i++){
            JSValue v=JS_GetPropertyUint32(c,parts,i);
            failed=JS_IsException(v)||payload_value(c,&data,v,NULL);JS_FreeValue(c,v);
        }
        JS_FreeValue(c,parts);
        if(failed){payload_drop(JS_GetRuntime(c),data);return JS_EXCEPTION;}
    }
    JSValue type=optional_property(c,argc>1?argv[1]:JS_UNDEFINED,"type");
    QueryText text={0};JSValue out=JS_EXCEPTION;
    if(!JS_IsException(type)&&(JS_IsUndefined(type)||!query_text(c,&text,type))){
        if(text.n&&memchr(text.p,0,text.n))text.p[0]=0;
        JSValue proto=JS_GetPropertyStr(c,target,"prototype");
        if(!JS_IsException(proto))out=blob_object(c,proto,data,text.p);
        JS_FreeValue(c,proto);
    }
    JS_FreeValue(c,type);js_free(c,text.p);payload_drop(JS_GetRuntime(c),data);return out;
}
static JSValue blob_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    WebBlob *b=JS_GetOpaque2(c,self,blob_class);
    if(!b)return key<3?settled(c,JS_EXCEPTION):JS_EXCEPTION;
    size_t n=b->bytes->len;
    if(key<3)return settled(c,payload_read(c,b->bytes,key));
    if(key==3)return JS_NewUint32(c,(uint32_t)n);
    if(key==4)return JS_NewString(c,b->type);
    int64_t range[2]={0,(int64_t)n};
    for(int i=0;i<2&&i<argc;i++){
        if(JS_IsUndefined(argv[i]))continue;
        double value=0;
        if(JS_ToFloat64(c,&value,argv[i])<0)return JS_EXCEPTION;
        int64_t pos=isnan(value)?0:(int64_t)CLAMP(value,-(double)n,(double)n);
        range[i]=pos<0?(int64_t)n+pos:pos;
    }
    QueryText type={0};
    if(argc>2&&!JS_IsUndefined(argv[2])&&query_text(c,&type,argv[2]))return JS_EXCEPTION;
    if(type.n&&memchr(type.p,0,type.n))type.p[0]=0;
    Payload *slice=NULL;
    size_t length=(size_t)MAX((int64_t)0,range[1]-range[0]);
    JSValue out=payload_append(c,&slice,b->bytes->data+range[0],length)?JS_EXCEPTION:
        blob_object(c,JS_UNDEFINED,slice,type.p);
    payload_drop(JS_GetRuntime(c),slice);js_free(c,type.p);return out;
}
static int blob_begin(JSContext *c,JSValueConst global){
    JSValue ab=JS_GetPropertyStr(c,global,"ArrayBuffer");
    intrinsic_is_view=JS_GetPropertyStr(c,ab,"isView");JS_FreeValue(c,ab);
    form_constructor=JS_GetPropertyStr(c,global,"FormData");
    if(JS_IsException(intrinsic_is_view)||JS_IsException(form_constructor))return -1;
    const JSClassDef def={.class_name="Blob",.finalizer=blob_free};
    JS_NewClassID(&blob_class);
    if(JS_NewClass(JS_GetRuntime(c),blob_class,&def))return -1;
    JSValue proto=JS_NewObject(c);JS_SetClassProto(c,blob_class,JS_DupValue(c,proto));
    JSValue ctor=JS_NewCFunctionMagic(c,blob_new,"Blob",0,JS_CFUNC_constructor_magic,0);
    if(JS_SetConstructor(c,ctor,proto)<0){JS_FreeValue(c,ctor);JS_FreeValue(c,proto);return -1;}
    web_label(c,global,proto,"Blob");
    media_getset(c,proto,"size",blob_call,3,0);media_getset(c,proto,"type",blob_call,4,0);
    method(c,proto,"text",blob_call,0,READ_TEXT);method(c,proto,"bytes",blob_call,0,READ_BYTES);
    method(c,proto,"arrayBuffer",blob_call,0,READ_ARRAYBUFFER);method(c,proto,"slice",blob_call,0,5);
    JS_FreeValue(c,proto);return JS_SetPropertyStr(c,global,"Blob",ctor)<0?-1:0;
}
static void blob_end(JSContext *c){JS_FreeValue(c,intrinsic_is_view);JS_FreeValue(c,form_constructor);}
#endif
