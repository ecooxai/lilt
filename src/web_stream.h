#ifndef LILT_WEB_STREAM_H
#define LILT_WEB_STREAM_H
/* In-realm WHATWG default streams and readers. Finite immutable payloads
 * take a small fast path. JS values and the bounded queue live entirely in
 * the isolated runtime; no controller has a host handle. */
enum { STREAM_QUEUE_MAX=256, STREAM_READ_MAX=32 };
typedef struct {JSValue item;double weight;} StreamEntry;
typedef struct {
    Payload *bytes;
    JSValue reader,source,controller,pull,cancel,size,error;
    StreamEntry *queue;
    size_t offset;
    double water,total;
    unsigned head,count,cap;
    int disturbed,closed,locked,failed,closing,started,pulling,again;
} ByteStream;
typedef struct {
    JSValue stream,closed,resolve,reject,waiting[STREAM_READ_MAX][2];
    unsigned count;
} ByteReader;
typedef struct {JSValue stream;} PullController;
static JSClassID byte_stream_class,byte_reader_class,pull_class;
static JSValue promise_then;
static int byte_pull(JSContext *,ByteStream *);
static void byte_stream_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    ByteStream *s=JS_GetOpaque(self,byte_stream_class);if(!s)return;
    JS_MarkValue(rt,s->reader,mark);JS_MarkValue(rt,s->source,mark);
    JS_MarkValue(rt,s->controller,mark);JS_MarkValue(rt,s->pull,mark);
    JS_MarkValue(rt,s->cancel,mark);JS_MarkValue(rt,s->size,mark);
    JS_MarkValue(rt,s->error,mark);
    for(unsigned i=0;i<s->count;i++)JS_MarkValue(rt,s->queue[(s->head+i)%s->cap].item,mark);
}
static void byte_queue_clear(JSRuntime *rt,ByteStream *s){
    while(s->count){
        JS_FreeValueRT(rt,s->queue[s->head].item);s->head=(s->head+1)%s->cap;s->count--;
    }
    js_free_rt(rt,s->queue);s->queue=NULL;s->head=s->cap=0;s->total=0;
}
static void byte_source_drop(JSRuntime *rt,ByteStream *s){
    JS_FreeValueRT(rt,s->source);JS_FreeValueRT(rt,s->controller);JS_FreeValueRT(rt,s->pull);
    JS_FreeValueRT(rt,s->cancel);JS_FreeValueRT(rt,s->size);
    s->source=s->controller=s->pull=s->cancel=s->size=JS_UNDEFINED;
}
static void byte_stream_free(JSRuntime *rt,JSValue self){
    ByteStream *s=JS_GetOpaque(self,byte_stream_class);
    if(!s)return;
    JS_FreeValueRT(rt,s->reader);JS_FreeValueRT(rt,s->error);
    byte_source_drop(rt,s);byte_queue_clear(rt,s);payload_drop(rt,s->bytes);js_free_rt(rt,s);
}
static void byte_reader_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    ByteReader *r=JS_GetOpaque(self,byte_reader_class);if(!r)return;
    JS_MarkValue(rt,r->stream,mark);JS_MarkValue(rt,r->closed,mark);
    JS_MarkValue(rt,r->resolve,mark);JS_MarkValue(rt,r->reject,mark);
    for(unsigned i=0;i<r->count;i++)for(int k=0;k<2;k++)JS_MarkValue(rt,r->waiting[i][k],mark);
}
static void byte_reader_free(JSRuntime *rt,JSValue self){
    ByteReader *r=JS_GetOpaque(self,byte_reader_class);if(!r)return;
    JS_FreeValueRT(rt,r->stream);JS_FreeValueRT(rt,r->closed);
    JS_FreeValueRT(rt,r->resolve);JS_FreeValueRT(rt,r->reject);
    for(unsigned i=0;i<r->count;i++)for(int k=0;k<2;k++)JS_FreeValueRT(rt,r->waiting[i][k]);
    js_free_rt(rt,r);
}
static void ctrl_free(JSRuntime *rt,JSValue self){
    PullController *ctrl=JS_GetOpaque(self,pull_class);
    if(ctrl){JS_FreeValueRT(rt,ctrl->stream);js_free_rt(rt,ctrl);}
}
static void ctrl_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    PullController *ctrl=JS_GetOpaque(self,pull_class);if(ctrl)JS_MarkValue(rt,ctrl->stream,mark);
}
static JSValue byte_stream_make(JSContext *c,Payload *data){
    JSValue obj=JS_NewObjectClass(c,byte_stream_class);
    if(JS_IsException(obj))return obj;
    ByteStream *s=js_mallocz(c,sizeof *s);
    if(!s){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    s->source=s->controller=s->pull=s->cancel=s->size=s->error=s->reader=JS_UNDEFINED;
    s->bytes=payload_ref(data);s->water=1;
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
/* Settle an outstanding read only after detaching its callbacks. */
static int byte_reply(JSContext *c,ByteReader *r,JSValue item,int failed){
    if(JS_IsException(item))return -1;
    JSValue fire=r->waiting[0][failed];
    JS_FreeValue(c,r->waiting[0][!failed]);
    r->count--;memmove(r->waiting,r->waiting+1,r->count*sizeof r->waiting[0]);
    JSValue v=JS_Call(c,fire,JS_UNDEFINED,1,&item);
    JS_FreeValue(c,item);JS_FreeValue(c,fire);JS_FreeValue(c,v);
    return JS_IsException(v)?-1:0;
}
static int byte_finish(JSContext *c,ByteReader *r,int failed,JSValueConst reason){
    JSValue val=JS_Call(c,failed?r->reject:r->resolve,JS_UNDEFINED,1,&reason);
    if(JS_IsException(val))return -1;
    JS_FreeValue(c,val);
    while(r->count){
        JSValue item=failed?JS_DupValue(c,reason):byte_item(c,JS_UNDEFINED,1);
        if(byte_reply(c,r,item,failed))return -1;
    }
    return 0;
}
static int byte_end(JSContext *c,ByteStream *s,int failed,JSValueConst reason){
    if(s->closed)return 0;
    s->closed=1;s->failed=failed;s->error=JS_DupValue(c,reason);
    byte_queue_clear(JS_GetRuntime(c),s);byte_source_drop(JS_GetRuntime(c),s);
    JSValue keep=JS_DupValue(c,s->reader);
    ByteReader *r=JS_GetOpaque(keep,byte_reader_class);
    int rc=r?byte_finish(c,r,failed,reason):0;JS_FreeValue(c,keep);return rc;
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
    if(s->closed&&byte_finish(c,r,s->failed,s->error)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    s->reader=JS_DupValue(c,obj);s->locked=1;return obj;
}
static int byte_release(JSContext *c,ByteReader *r,ByteStream *s){
    JS_ThrowTypeError(c,"Reader lock released");JSValue err=JS_GetException(c);
    int closed=s->closed;s->locked=0;
    JS_FreeValue(c,s->reader);s->reader=JS_UNDEFINED;
    JS_FreeValue(c,r->stream);r->stream=JS_UNDEFINED;
    int rc=0;
    if(closed){
        JS_FreeValue(c,r->closed);r->closed=media_promise(c,JS_DupValue(c,err),1);
        if(JS_IsException(r->closed))rc=-1;
    }else rc=byte_finish(c,r,1,err);
    JS_FreeValue(c,err);return rc;
}
/* Capture Promise.prototype.then before any page script can replace it. */
static JSValue byte_then(JSContext *c,JSValue promise,JSCFunctionData *cb,int stage,JSValueConst hold){
    if(JS_IsException(promise))return JS_EXCEPTION;
    JSValue callbacks[2];
    callbacks[0]=JS_NewCFunctionData(c,cb,1,stage,1,&hold);
    callbacks[1]=JS_NewCFunctionData(c,cb,1,stage+1,1,&hold);
    JSValue v=JS_IsException(callbacks[0])||JS_IsException(callbacks[1])?JS_EXCEPTION:
        JS_Call(c,promise_then,promise,2,callbacks);
    JS_FreeValue(c,callbacks[0]);JS_FreeValue(c,callbacks[1]);JS_FreeValue(c,promise);return v;
}
static JSValue byte_after(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int stage,JSValue *state){
    (void)self;
    JSValue x=argc?argv[0]:JS_UNDEFINED;
    if(stage==4)return JS_UNDEFINED;
    if(stage==5)return JS_Throw(c,JS_DupValue(c,x));
    PullController *ctrl=JS_GetOpaque(state[0],pull_class);
    ByteStream *s=ctrl?JS_GetOpaque(ctrl->stream,byte_stream_class):NULL;
    if(!s||s->closed)return JS_UNDEFINED;
    if(stage&1)return byte_end(c,s,1,x)?JS_EXCEPTION:JS_UNDEFINED;
    if(stage==0)s->started=1;
    else{
        s->pulling=0;
        if(!s->again)return JS_UNDEFINED;
        s->again=0;
    }
    return byte_pull(c,s)?JS_EXCEPTION:JS_UNDEFINED;
}
static int byte_pull(JSContext *c,ByteStream *s){
    if(s->closed||s->closing||!s->started||JS_IsUndefined(s->pull))return 0;
    ByteReader *r=JS_GetOpaque(s->reader,byte_reader_class);
    if((!r||!r->count)&&s->total>=s->water)return 0;
    if(s->pulling){s->again=1;return 0;}
    s->pulling=1;
    JSValue ctrl=JS_DupValue(c,s->controller),fn=JS_DupValue(c,s->pull),source=JS_DupValue(c,s->source);
    JSValue v=JS_Call(c,fn,source,1,&ctrl);
    JS_FreeValue(c,fn);JS_FreeValue(c,source);
    JSValue after=byte_then(c,settled(c,v),byte_after,2,ctrl);
    JS_FreeValue(c,ctrl);JS_FreeValue(c,after);
    return JS_IsException(after)?-1:0;
}
static JSValue byte_cancel(JSContext *c,ByteStream *s,JSValueConst reason){
    s->disturbed=1;
    if(s->closed)return media_promise(c,JS_DupValue(c,s->error),s->failed);
    JSValue src=JS_DupValue(c,s->source),fn=JS_DupValue(c,s->cancel);
    int error=byte_end(c,s,0,JS_UNDEFINED);
    JSValue v=error?JS_EXCEPTION:JS_IsUndefined(fn)?JS_UNDEFINED:JS_Call(c,fn,src,1,&reason);
    JS_FreeValue(c,src);JS_FreeValue(c,fn);
    return byte_then(c,settled(c,v),byte_after,4,JS_UNDEFINED);
}
static int byte_queue_push(JSContext *c,ByteStream *s,JSValueConst chunk){
    double weight=1;
    if(!JS_IsUndefined(s->size)){
        JSValue fn=JS_DupValue(c,s->size);
        JSValue n=JS_Call(c,fn,JS_UNDEFINED,1,&chunk);JS_FreeValue(c,fn);
        if(JS_IsException(n))return -1;
        int bad=JS_ToFloat64(c,&weight,n)<0;JS_FreeValue(c,n);
        if(bad)return -1;
        if(!isfinite(weight)||weight<0){JS_ThrowRangeError(c,"Invalid chunk size");return -1;}
        if(s->closed||s->closing){JS_ThrowTypeError(c,"Closed while measuring chunk");return -1;}
    }
    if(s->count>=STREAM_QUEUE_MAX||!isfinite(s->total+weight)){
        JS_ThrowRangeError(c,"Local stream queue limit");return -1;
    }
    if(s->count==s->cap){
        unsigned cap=s->cap?s->cap*2:4;
        StreamEntry *q=js_malloc(c,sizeof *q*cap);if(!q)return -1;
        for(unsigned i=0;i<s->count;i++)q[i]=s->queue[(s->head+i)%s->cap];
        js_free(c,s->queue);s->queue=q;s->head=0;s->cap=cap;
    }
    s->queue[(s->head+s->count++)%s->cap]=(StreamEntry){JS_DupValue(c,chunk),weight};
    s->total+=weight;return 0;
}
enum {CTRL_DESIRED,CTRL_ENQUEUE,CTRL_CLOSE,CTRL_ERROR};
static JSValue ctrl_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    PullController *ctrl=JS_GetOpaque2(c,self,pull_class);if(!ctrl)return JS_EXCEPTION;
    ByteStream *s=JS_GetOpaque2(c,ctrl->stream,byte_stream_class);if(!s)return JS_EXCEPTION;
    JSValue arg=argc?argv[0]:JS_UNDEFINED;
    if(op==CTRL_DESIRED)return s->failed?JS_NULL:JS_NewFloat64(c,s->closed?0:s->water-s->total);
    if(op==CTRL_ERROR)return byte_end(c,s,1,arg)?JS_EXCEPTION:JS_UNDEFINED;
    if(s->closed||s->closing)return JS_ThrowTypeError(c,"Controller already closed");
    if(op==CTRL_CLOSE){
        s->closing=1;
        if(!s->count&&byte_end(c,s,0,JS_UNDEFINED))return JS_EXCEPTION;
        return JS_UNDEFINED;
    }
    ByteReader *r=JS_GetOpaque(s->reader,byte_reader_class);
    if(r&&r->count){
        JSValue keep=JS_DupValue(c,s->reader);
        int rc=byte_reply(c,r,byte_item(c,JS_DupValue(c,arg),0),0);
        JS_FreeValue(c,keep);if(rc)return JS_EXCEPTION;
    }else if(byte_queue_push(c,s,arg)){
        JSValue err=JS_GetException(c);
        if(byte_end(c,s,1,err)){JS_FreeValue(c,err);return JS_EXCEPTION;}
        return JS_Throw(c,err);
    }
    return byte_pull(c,s)?JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue byte_read(JSContext *c,ByteReader *r){
    ByteStream *s=JS_GetOpaque(r->stream,byte_stream_class);
    if(!s)return body_reject(c,"Released reader");
    s->disturbed=1;
    if(s->failed)return media_promise(c,JS_DupValue(c,s->error),1);
    if(s->closed)return settled(c,byte_item(c,JS_UNDEFINED,1));
    if(s->bytes){
        size_t n=MIN((size_t)16384,s->bytes->len-s->offset);
        JSValue chunk=payload_binary(c,s->bytes->data+s->offset,n,1);
        if(JS_IsException(chunk))return settled(c,chunk);
        s->offset+=n;
        if(s->offset==s->bytes->len&&byte_end(c,s,0,JS_UNDEFINED)){
            JS_FreeValue(c,chunk);return JS_EXCEPTION;
        }
        return settled(c,byte_item(c,chunk,0));
    }
    if(s->count){
        StreamEntry entry=s->queue[s->head];
        s->head=(s->head+1)%s->cap;s->count--;
        s->total=s->count?MAX(s->total-entry.weight,0):0;
        int rc=!s->count&&s->closing?byte_end(c,s,0,JS_UNDEFINED):byte_pull(c,s);
        if(rc){JS_FreeValue(c,entry.item);return JS_EXCEPTION;}
        return settled(c,byte_item(c,entry.item,0));
    }
    if(r->count>=STREAM_READ_MAX)return body_reject(c,"Pending read limit");
    JSValue promise=JS_NewPromiseCapability(c,r->waiting[r->count]);
    if(JS_IsException(promise))return promise;
    r->count++;
    if(byte_pull(c,s)){JS_FreeValue(c,promise);return JS_EXCEPTION;}
    return promise;
}
static JSValue byte_reader_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    ByteReader *r=JS_GetOpaque2(c,self,byte_reader_class);
    if(!r)return op==2?JS_EXCEPTION:settled(c,JS_EXCEPTION);
    if(op==3)return JS_DupValue(c,r->closed);
    ByteStream *s=JS_GetOpaque(r->stream,byte_stream_class);
    if(!s)return op==2?JS_UNDEFINED:body_reject(c,"Released reader");
    if(op==2)return byte_release(c,r,s)?JS_EXCEPTION:JS_UNDEFINED;
    if(op==1)return byte_cancel(c,s,argc?argv[0]:JS_UNDEFINED);
    return byte_read(c,r);
}
static JSValue byte_stream_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    if(op==3){
        WebBlob *blob=JS_GetOpaque2(c,self,blob_class);
        return blob?byte_stream_make(c,blob->bytes):JS_EXCEPTION;
    }
    ByteStream *s=JS_GetOpaque2(c,self,byte_stream_class);
    if(!s)return op==2?settled(c,JS_EXCEPTION):JS_EXCEPTION;
    if(!op)return JS_NewBool(c,s->locked);
    if(op==1){
        JSValue mode=optional_property(c,argc?argv[0]:JS_UNDEFINED,"mode");
        if(JS_IsException(mode))return JS_EXCEPTION;
        if(!JS_IsUndefined(mode)){
            const char *kind=JS_ToCString(c,mode);JS_FreeValue(c,mode);
            if(!kind)return JS_EXCEPTION;
            int byob=!strcmp(kind,"byob");JS_FreeCString(c,kind);
            return JS_ThrowTypeError(c,"%s",byob?"BYOB readers not implemented":"Unknown reader mode");
        }
        return byte_lock(c,self);
    }
    if(s->locked)return body_reject(c,"Locked stream");
    return byte_cancel(c,s,argc?argv[0]:JS_UNDEFINED);
}
/* Queue sizing objects use realm-local size functions shared by all
 * instances, as web code often tests their identity. */
typedef struct {double mark;} StreamStrategy;
static JSClassID strategy_class[2];
static JSValue strategy_size[2];
static void strategy_free(JSRuntime *rt,JSValue self){
    StreamStrategy *s=JS_GetOpaque(self,JS_GetClassID(self));js_free_rt(rt,s);
}
static JSValue strategy_method(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int type){
    (void)self;
    if(!type)return JS_NewInt32(c,1);
    if(!argc)return JS_ThrowTypeError(c,"Expected a byteLength property");
    return JS_GetPropertyStr(c,argv[0],"byteLength");
}
static JSValue strategy_get(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int code){
    (void)argc;(void)argv;
    StreamStrategy *s=JS_GetOpaque2(c,self,strategy_class[code&1]);if(!s)return JS_EXCEPTION;
    return code>=2?JS_DupValue(c,strategy_size[code&1]):JS_NewFloat64(c,s->mark);
}
static JSValue strategy_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int type){
    JSValue m=optional_property(c,argc?argv[0]:JS_UNDEFINED,"highWaterMark");
    if(JS_IsException(m))return m;
    if(JS_IsUndefined(m))return JS_ThrowTypeError(c,"highWaterMark is required");
    double n;
    int bad=JS_ToFloat64(c,&n,m)<0;JS_FreeValue(c,m);if(bad)return JS_EXCEPTION;
    JSValue proto=JS_GetPropertyStr(c,target,"prototype");if(JS_IsException(proto))return proto;
    JSValue obj=JS_NewObjectProtoClass(c,proto,strategy_class[type]);JS_FreeValue(c,proto);
    if(JS_IsException(obj))return obj;
    StreamStrategy *s=js_malloc(c,sizeof *s);if(!s){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    s->mark=n;JS_SetOpaque(obj,s);return obj;
}
static int strategies_begin(JSContext *c,JSValueConst global){
    for(int i=0;i<2;i++){
        const char *name=i?"ByteLengthQueuingStrategy":"CountQueuingStrategy";
        const JSClassDef def={.class_name=name,.finalizer=strategy_free};
        JS_NewClassID(&strategy_class[i]);
        if(JS_NewClass(JS_GetRuntime(c),strategy_class[i],&def))return -1;
        JSValue proto=JS_NewObject(c);
        JS_SetClassProto(c,strategy_class[i],JS_DupValue(c,proto));
        JSValue ctor=JS_NewCFunctionMagic(c,strategy_new,name,1,JS_CFUNC_constructor_magic,i);
        if(JS_SetConstructor(c,ctor,proto)<0){JS_FreeValue(c,proto);JS_FreeValue(c,ctor);return -1;}
        web_label(c,global,proto,name);
        strategy_size[i]=JS_NewCFunctionMagic(c,strategy_method,"size",i,JS_CFUNC_generic_magic,i);
        media_getset(c,proto,"highWaterMark",strategy_get,i,0);
        media_getset(c,proto,"size",strategy_get,i+2,0);
        JS_FreeValue(c,proto);
        if(JS_SetPropertyStr(c,global,name,ctor)<0)return -1;
    }
    return 0;
}
static void byte_streams_end(JSContext *c){
    for(int i=0;i<2;i++)JS_FreeValue(c,strategy_size[i]);
    JS_FreeValue(c,promise_then);
}
static int read_method(JSContext *c,JSValueConst source,const char *key,JSValue *dst){
    JSValue v=optional_property(c,source,key);
    if(JS_IsException(v))return -1;
    if(!JS_IsUndefined(v)&&!JS_IsFunction(c,v)){
        JS_FreeValue(c,v);JS_ThrowTypeError(c,"%s must be callable",key);return -1;
    }
    *dst=v;return 0;
}
static JSValue byte_stream_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int op){
    if(op==2)return JS_ThrowTypeError(c,"Illegal constructor");
    if(op){
        if(!argc)return JS_ThrowTypeError(c,"Expected a stream");
        JSValue proto=JS_GetPropertyStr(c,target,"prototype");if(JS_IsException(proto))return proto;
        JSValue reader=byte_lock(c,argv[0]);
        if(!JS_IsException(reader)&&JS_IsObject(proto)&&JS_SetPrototype(c,reader,proto)<0){
            JS_FreeValue(c,reader);reader=JS_EXCEPTION;
        }
        JS_FreeValue(c,proto);return reader;
    }
    JSValue source=argc?argv[0]:JS_UNDEFINED,strategy=argc>1?argv[1]:JS_UNDEFINED;
    if(!JS_IsUndefined(source)&&!JS_IsObject(source))return JS_ThrowTypeError(c,"Invalid stream source");
    if(!JS_IsUndefined(strategy)&&!JS_IsNull(strategy)&&!JS_IsObject(strategy))
        return JS_ThrowTypeError(c,"Invalid queuing strategy");
    JSValue obj=byte_stream_make(c,NULL),start_fn=JS_UNDEFINED;
    if(JS_IsException(obj))return obj;
    ByteStream *s=JS_GetOpaque(obj,byte_stream_class);
    JSValue proto=JS_GetPropertyStr(c,target,"prototype");
    if(JS_IsException(proto))goto fail;
    int bad=JS_IsObject(proto)&&JS_SetPrototype(c,obj,proto)<0;
    JS_FreeValue(c,proto);if(bad)goto fail;
    JSValue mark=optional_property(c,strategy,"highWaterMark");
    if(JS_IsException(mark))goto fail;
    bad=!JS_IsUndefined(mark)&&JS_ToFloat64(c,&s->water,mark)<0;
    JS_FreeValue(c,mark);if(bad)goto fail;
    if(read_method(c,strategy,"size",&s->size)||
       read_method(c,source,"cancel",&s->cancel)||read_method(c,source,"pull",&s->pull)||
       read_method(c,source,"start",&start_fn))goto fail;
    JSValue type=optional_property(c,source,"type");
    if(JS_IsException(type))goto fail;
    if(!JS_IsUndefined(type)){
        const char *kind=JS_ToCString(c,type);JS_FreeValue(c,type);
        if(!kind)goto fail;
        int bytes=!strcmp(kind,"bytes");JS_FreeCString(c,kind);
        JS_ThrowTypeError(c,"%s",bytes?"Only default streams are available":"Unknown stream type");goto fail;
    }
    if(isnan(s->water)||s->water<0){JS_ThrowRangeError(c,"Invalid high water mark");goto fail;}
    JSValue ctrl=JS_NewObjectClass(c,pull_class);if(JS_IsException(ctrl))goto fail;
    PullController *p=js_mallocz(c,sizeof *p);
    if(!p){JS_FreeValue(c,ctrl);goto fail;}
    JS_SetOpaque(ctrl,p);p->stream=JS_DupValue(c,obj);
    s->controller=JS_DupValue(c,ctrl);
    s->source=JS_DupValue(c,source);
    JSValue result=JS_IsUndefined(start_fn)?JS_UNDEFINED:JS_Call(c,start_fn,source,1,&ctrl);
    if(JS_IsException(result)){JS_FreeValue(c,ctrl);goto fail;}
    JSValue after=byte_then(c,settled(c,result),byte_after,0,ctrl);
    JS_FreeValue(c,ctrl);JS_FreeValue(c,after);
    if(JS_IsException(after))goto fail;
    JS_FreeValue(c,start_fn);return obj;
fail:
    JS_FreeValue(c,start_fn);JS_FreeValue(c,obj);return JS_EXCEPTION;
}
static int byte_streams_begin(JSContext *c,JSValueConst global){
    JSValue ctor=JS_GetPropertyStr(c,global,"Promise");
    JSValue proto=JS_GetPropertyStr(c,ctor,"prototype");JS_FreeValue(c,ctor);
    promise_then=JS_GetPropertyStr(c,proto,"then");JS_FreeValue(c,proto);
    if(!JS_IsFunction(c,promise_then))return -1;
    const JSClassDef ds={.class_name="ReadableStream",.finalizer=byte_stream_free,.gc_mark=byte_stream_mark};
    const JSClassDef dr={.class_name="ReadableStreamDefaultReader",.finalizer=byte_reader_free,.gc_mark=byte_reader_mark};
    const JSClassDef dc={.class_name="ReadableStreamDefaultController",.finalizer=ctrl_free,.gc_mark=ctrl_mark};
    JS_NewClassID(&byte_stream_class);JS_NewClassID(&byte_reader_class);JS_NewClassID(&pull_class);
    if(JS_NewClass(JS_GetRuntime(c),byte_stream_class,&ds)||JS_NewClass(JS_GetRuntime(c),byte_reader_class,&dr)||
       JS_NewClass(JS_GetRuntime(c),pull_class,&dc))return -1;
    for(int type=0;type<3;type++){
        const char *name=type==2?dc.class_name:type?dr.class_name:ds.class_name;
        JSValue p=JS_NewObject(c);
        JS_SetClassProto(c,type==2?pull_class:type?byte_reader_class:byte_stream_class,JS_DupValue(c,p));
        JSValue cls=JS_NewCFunctionMagic(c,byte_stream_new,name,type==1,JS_CFUNC_constructor_magic,type);
        if(JS_SetConstructor(c,cls,p)<0){JS_FreeValue(c,p);JS_FreeValue(c,cls);return -1;}
        web_label(c,global,p,name);
        if(type==2){
            media_getset(c,p,"desiredSize",ctrl_call,CTRL_DESIRED,0);
            method(c,p,"enqueue",ctrl_call,0,CTRL_ENQUEUE);
            method(c,p,"close",ctrl_call,0,CTRL_CLOSE);method(c,p,"error",ctrl_call,0,CTRL_ERROR);
        }else if(type==1){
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
    return strategies_begin(c,global);
}
#endif
