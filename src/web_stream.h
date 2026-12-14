#ifndef LILT_WEB_STREAM_H
#define LILT_WEB_STREAM_H
/* Finite byte streams: immutable Blob and Response payloads and a
 * cancelable empty stream. No bytes are pulled from native resources. */
typedef struct {
    Payload *bytes;JSValue reader;
    size_t offset;int disturbed,closed,locked;
} ByteStream;
typedef struct {
    JSValue stream,closed,resolve,reject,waiting[8];
    unsigned count;
} ByteReader;
static JSClassID byte_stream_class,byte_reader_class;
static void byte_stream_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    ByteStream *s=JS_GetOpaque(self,byte_stream_class);if(s)JS_MarkValue(rt,s->reader,mark);
}
static void byte_stream_free(JSRuntime *rt,JSValue self){
    ByteStream *s=JS_GetOpaque(self,byte_stream_class);
    if(s){JS_FreeValueRT(rt,s->reader);payload_drop(rt,s->bytes);js_free_rt(rt,s);}
}
static void byte_reader_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    ByteReader *r=JS_GetOpaque(self,byte_reader_class);if(!r)return;
    JS_MarkValue(rt,r->stream,mark);JS_MarkValue(rt,r->closed,mark);
    JS_MarkValue(rt,r->resolve,mark);JS_MarkValue(rt,r->reject,mark);
    for(unsigned i=0;i<r->count;i++)JS_MarkValue(rt,r->waiting[i],mark);
}
static void byte_reader_free(JSRuntime *rt,JSValue self){
    ByteReader *r=JS_GetOpaque(self,byte_reader_class);if(!r)return;
    JS_FreeValueRT(rt,r->stream);JS_FreeValueRT(rt,r->closed);
    JS_FreeValueRT(rt,r->resolve);JS_FreeValueRT(rt,r->reject);
    for(unsigned i=0;i<r->count;i++)JS_FreeValueRT(rt,r->waiting[i]);
    js_free_rt(rt,r);
}
static JSValue byte_stream_make(JSContext *c,Payload *data){
    JSValue obj=JS_NewObjectClass(c,byte_stream_class);
    if(JS_IsException(obj))return obj;
    ByteStream *s=js_mallocz(c,sizeof *s);
    if(!s){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    s->reader=JS_UNDEFINED;s->bytes=payload_ref(data);
    JS_SetOpaque(obj,s);return obj;
}
static JSValue byte_item(JSContext *c,JSValue value,int done){
    if(JS_IsException(value))return value;
    JSValue item=JS_NewObject(c);
    if(JS_IsException(item)){JS_FreeValue(c,value);return item;}
    if(JS_DefinePropertyValueStr(c,item,"value",value,JS_PROP_C_W_E)<0||
       JS_DefinePropertyValueStr(c,item,"done",JS_NewBool(c,done),JS_PROP_C_W_E)<0){
        JS_FreeValue(c,item);return JS_EXCEPTION;
    }
    return item;
}
static int byte_finish(JSContext *c,ByteReader *r){
    JSValue val=JS_Call(c,r->resolve,JS_UNDEFINED,0,NULL);
    if(JS_IsException(val))return -1;
    JS_FreeValue(c,val);
    for(unsigned i=0;i<r->count;i++){
        JSValue event=byte_item(c,JS_UNDEFINED,1);if(JS_IsException(event))return -1;
        val=JS_Call(c,r->waiting[i],JS_UNDEFINED,1,&event);JS_FreeValue(c,event);
        if(JS_IsException(val))return -1;
        JS_FreeValue(c,val);JS_FreeValue(c,r->waiting[i]);r->waiting[i]=JS_UNDEFINED;
    }
    r->count=0;return 0;
}
static JSValue byte_lock(JSContext *c,JSValueConst stream){
    ByteStream *s=JS_GetOpaque2(c,stream,byte_stream_class);if(!s)return JS_EXCEPTION;
    if(s->locked)return JS_ThrowTypeError(c,"Stream already locked");
    JSValue obj=JS_NewObjectClass(c,byte_reader_class);if(JS_IsException(obj))return obj;
    ByteReader *r=js_mallocz(c,sizeof *r);
    if(!r){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,r);r->stream=JS_DupValue(c,stream);
    JSValue callbacks[2];r->closed=JS_NewPromiseCapability(c,callbacks);
    if(JS_IsException(r->closed)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    r->resolve=callbacks[0];r->reject=callbacks[1];
    if(s->closed&&byte_finish(c,r)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    s->reader=JS_DupValue(c,obj);s->locked=1;return obj;
}
static JSValue byte_reader_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    (void)argc;(void)argv;
    ByteReader *r=JS_GetOpaque2(c,self,byte_reader_class);if(!r)return JS_EXCEPTION;
    if(op==3)return JS_DupValue(c,r->closed);
    ByteStream *s=JS_GetOpaque(r->stream,byte_stream_class);
    if(!s)return op==2?JS_UNDEFINED:body_reject(c,"Released reader");
    if(op==2){
        if(r->count)return JS_ThrowTypeError(c,"Pending reads");
        if(!s->closed){
            JS_ThrowTypeError(c,"Released reader");JSValue err=JS_GetException(c);
            JSValue v=JS_Call(c,r->reject,JS_UNDEFINED,1,&err);JS_FreeValue(c,err);
            if(JS_IsException(v))return JS_EXCEPTION;
            JS_FreeValue(c,v);
        }
        s->locked=0;JS_FreeValue(c,s->reader);s->reader=JS_UNDEFINED;
        JS_FreeValue(c,r->stream);r->stream=JS_UNDEFINED;return JS_UNDEFINED;
    }
    s->disturbed=1;
    if(op==1){
        if(!s->closed){s->closed=1;if(byte_finish(c,r))return JS_EXCEPTION;}
        return media_promise(c,JS_UNDEFINED,0);
    }
    if(s->closed)return settled(c,byte_item(c,JS_UNDEFINED,1));
    if(!s->bytes){
        if(r->count>=G_N_ELEMENTS(r->waiting))return body_reject(c,"Pending read limit");
        JSValue fns[2],promise=JS_NewPromiseCapability(c,fns);
        if(!JS_IsException(promise)){
            r->waiting[r->count++]=fns[0];JS_FreeValue(c,fns[1]);
        }
        return promise;
    }
    size_t n=MIN((size_t)16384,s->bytes->len-s->offset);
    JSValue chunk=payload_binary(c,s->bytes->data+s->offset,n,1);
    if(JS_IsException(chunk))return settled(c,chunk);
    s->offset+=n;
    if(s->offset==s->bytes->len){
        s->closed=1;
        if(byte_finish(c,r)){JS_FreeValue(c,chunk);return JS_EXCEPTION;}
    }
    return settled(c,byte_item(c,chunk,0));
}
static JSValue byte_stream_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    if(op==3){
        WebBlob *blob=JS_GetOpaque2(c,self,blob_class);
        return blob?byte_stream_make(c,blob->bytes):JS_EXCEPTION;
    }
    ByteStream *s=JS_GetOpaque2(c,self,byte_stream_class);if(!s)return JS_EXCEPTION;
    if(!op)return JS_NewBool(c,s->locked);
    if(op==1){
        JSValue mode=optional_property(c,argc?argv[0]:JS_UNDEFINED,"mode");
        if(JS_IsException(mode))return JS_EXCEPTION;
        int byob=!JS_IsUndefined(mode);JS_FreeValue(c,mode);
        if(byob)return JS_ThrowTypeError(c,"BYOB readers not implemented");
        return byte_lock(c,self);
    }
    if(s->locked)return body_reject(c,"Locked stream");
    s->closed=s->disturbed=1;return media_promise(c,JS_UNDEFINED,0);
}
static JSValue byte_stream_new(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    (void)self;
    if(op)return argc?byte_lock(c,argv[0]):JS_ThrowTypeError(c,"Expected a stream");
    if(argc&&!JS_IsUndefined(argv[0]))return JS_ThrowTypeError(c,"Underlying sources not implemented");
    return byte_stream_make(c,NULL);
}
static int byte_streams_begin(JSContext *c,JSValueConst global){
    const JSClassDef ds={.class_name="ReadableStream",.finalizer=byte_stream_free,.gc_mark=byte_stream_mark};
    const JSClassDef dr={.class_name="ReadableStreamDefaultReader",.finalizer=byte_reader_free,.gc_mark=byte_reader_mark};
    JS_NewClassID(&byte_stream_class);JS_NewClassID(&byte_reader_class);
    if(JS_NewClass(JS_GetRuntime(c),byte_stream_class,&ds)||JS_NewClass(JS_GetRuntime(c),byte_reader_class,&dr))return -1;
    for(int reader=0;reader<2;reader++){
        const char *name=reader?"ReadableStreamDefaultReader":"ReadableStream";
        JSValue p=JS_NewObject(c);
        JS_SetClassProto(c,reader?byte_reader_class:byte_stream_class,JS_DupValue(c,p));
        JSValue cls=JS_NewCFunctionMagic(c,byte_stream_new,name,reader,JS_CFUNC_constructor_magic,reader);
        if(JS_SetConstructor(c,cls,p)<0){JS_FreeValue(c,p);JS_FreeValue(c,cls);return -1;}
        web_label(c,global,p,name);
        if(reader){
            method(c,p,"read",byte_reader_call,0,0);method(c,p,"cancel",byte_reader_call,0,1);
            method(c,p,"releaseLock",byte_reader_call,0,2);media_getset(c,p,"closed",byte_reader_call,3,0);
        }else{
            media_getset(c,p,"locked",byte_stream_call,0,0);
            method(c,p,"getReader",byte_stream_call,0,1);method(c,p,"cancel",byte_stream_call,0,2);
        }
        JS_FreeValue(c,p);if(JS_SetPropertyStr(c,global,name,cls)<0)return -1;
    }
    JSValue p=JS_GetClassProto(c,blob_class);
    method(c,p,"stream",byte_stream_call,0,3);JS_FreeValue(c,p);
    return 0;
}
#endif
