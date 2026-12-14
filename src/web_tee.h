#ifndef LILT_WEB_TEE_H
#define LILT_WEB_TEE_H
/* An opaque shared reader, at most one outstanding pull, and the same
 * bounded per-branch queues as a native default stream. A single output
 * is the identity transfer used by Request(input). Two outputs implement
 * ReadableStream.tee() or an independent Fetch body mirror. */
typedef struct {
    JSValue reader,branch[2],reason[2],pending,cancelled,cancel_resolve;
    int count,copy,stop[2],ended;
} WebTee;
static JSClassID tee_class;
static void tee_free(JSRuntime *rt,JSValue obj){
    WebTee *t=JS_GetOpaque(obj,tee_class);if(!t)return;
    JS_FreeValueRT(rt,t->reader);JS_FreeValueRT(rt,t->pending);
    JS_FreeValueRT(rt,t->cancelled);JS_FreeValueRT(rt,t->cancel_resolve);
    for(int i=0;i<t->count;i++){
        JS_FreeValueRT(rt,t->branch[i]);JS_FreeValueRT(rt,t->reason[i]);
    }
    js_free_rt(rt,t);
}
static void tee_mark(JSRuntime *rt,JSValueConst obj,JS_MarkFunc *mark){
    WebTee *t=JS_GetOpaque(obj,tee_class);if(!t)return;
    JS_MarkValue(rt,t->reader,mark);JS_MarkValue(rt,t->pending,mark);
    JS_MarkValue(rt,t->cancelled,mark);JS_MarkValue(rt,t->cancel_resolve,mark);
    for(int i=0;i<t->count;i++){
        JS_MarkValue(rt,t->branch[i],mark);JS_MarkValue(rt,t->reason[i],mark);
    }
}
static int tee_finish_cancel(JSContext *c,WebTee *t,JSValueConst value){
    if(t->ended)return 0;
    t->ended=1;
    JSValue v=JS_Call(c,t->cancel_resolve,JS_UNDEFINED,1,&value);
    JS_FreeValue(c,v);return JS_IsException(v)?-1:0;
}
static int tee_finish(JSContext *c,WebTee *t,int failure,JSValueConst reason){
    for(int i=0;i<t->count;i++)if(!t->stop[i]){
        ByteStream *s=JS_GetOpaque(t->branch[i],byte_stream_class);
        if(!failure)s->closing=1;
        if((failure||!s->count)&&byte_end(c,s,failure,reason))return -1;
    }
    return tee_finish_cancel(c,t,JS_UNDEFINED);
}
static JSValue tee_chunk_copy(JSContext *c,JSValueConst item){
    if(JS_GetClassID(item)!=uint8_class)return JS_ThrowTypeError(c,"Expected bytes in a Fetch body");
    size_t offset=0,n=0,step=0,cap=0;
    JSValue ab=codec_view(c,item,&offset,&n,&step);
    if(JS_IsException(ab))return ab;
    uint8_t *raw=JS_GetArrayBuffer(c,&cap,ab);
    JSValue clone=(!raw||offset>cap||n>cap-offset)?JS_ThrowTypeError(c,"Detached stream chunk"):
        payload_binary(c,raw+offset,n,1);
    JS_FreeValue(c,ab);return clone;
}
static JSValue tee_dispatch(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int failed,JSValue *state){
    (void)self;
    WebTee *t=JS_GetOpaque2(c,state[0],tee_class);if(!t)return JS_EXCEPTION;
    JS_FreeValue(c,t->pending);t->pending=JS_UNDEFINED;
    if(t->ended)return JS_UNDEFINED;
    if(!argc)return JS_ThrowTypeError(c,"Missing stream item");
    if(failed)return tee_finish(c,t,1,argv[0])?JS_EXCEPTION:JS_UNDEFINED;
    JSValue item=JS_GetPropertyStr(c,argv[0],"done");if(JS_IsException(item))return item;
    int done=JS_ToBool(c,item);JS_FreeValue(c,item);
    if(done)return tee_finish(c,t,0,JS_UNDEFINED)?JS_EXCEPTION:JS_UNDEFINED;
    item=JS_GetPropertyStr(c,argv[0],"value");if(JS_IsException(item))return item;
    JSValue copy=t->copy&&!t->stop[1]?tee_chunk_copy(c,item):JS_DupValue(c,item);
    int bad=JS_IsException(copy);
    for(int i=0;i<t->count&&!bad;i++)if(!t->stop[i]){
        ByteStream *b=JS_GetOpaque(t->branch[i],byte_stream_class);
        JSValue ctrl=JS_DupValue(c,b->controller);
        JSValue v=ctrl_call(c,ctrl,1,i?&copy:&item,CTRL_ENQUEUE);
        bad=JS_IsException(v);JS_FreeValue(c,v);JS_FreeValue(c,ctrl);
    }
    JS_FreeValue(c,item);JS_FreeValue(c,copy);
    if(bad){
        JSValue reason=JS_GetException(c);
        int error=tee_finish(c,t,1,reason);
        JS_FreeValue(c,reason);
        if(error)return JS_EXCEPTION;
    }
    return JS_UNDEFINED;
}
static JSValue tee_pull(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;(void)mode;
    WebTee *t=JS_GetOpaque2(c,self,tee_class);if(!t)return JS_EXCEPTION;
    if(t->ended)return JS_UNDEFINED;
    if(JS_IsUndefined(t->pending)){
        ByteReader *r=JS_GetOpaque(t->reader,byte_reader_class);
        t->pending=byte_then(c,byte_read(c,r),tee_dispatch,0,self);
    }
    return JS_DupValue(c,t->pending);
}
static JSValue tee_cancel(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int i){
    WebTee *t=JS_GetOpaque2(c,self,tee_class);if(!t)return JS_EXCEPTION;
    if(t->ended||t->stop[i])return JS_DupValue(c,t->cancelled);
    t->stop[i]=1;t->reason[i]=JS_DupValue(c,argc?argv[0]:JS_UNDEFINED);
    if(t->count==1||t->stop[1-i]){
        JSValue reason=t->count==1?JS_DupValue(c,t->reason[0]):JS_NewArray(c);
        if(JS_IsException(reason))return reason;
        if(t->count==2)for(int j=0;j<2;j++){
            if(JS_DefinePropertyValueUint32(c,reason,j,JS_DupValue(c,t->reason[j]),JS_PROP_C_W_E)<0){
                JS_FreeValue(c,reason);return JS_EXCEPTION;
            }
        }
        ByteReader *r=JS_GetOpaque(t->reader,byte_reader_class);
        JSValue p=byte_cancel(c,JS_GetOpaque(r->stream,byte_stream_class),reason);
        JS_FreeValue(c,reason);
        int bad=JS_IsException(p)||tee_finish_cancel(c,t,p);
        JS_FreeValue(c,p);if(bad)return JS_EXCEPTION;
    }
    return JS_DupValue(c,t->cancelled);
}
static int tee_split(JSContext *c,JSValueConst stream,JSValue *out,int count,int copy){
    JSValue obj=JS_NewObjectClass(c,tee_class);if(JS_IsException(obj))return -1;
    WebTee *t=js_mallocz(c,sizeof *t);if(!t){JS_FreeValue(c,obj);return -1;}
    JS_SetOpaque(obj,t);t->count=count;t->copy=copy;
    t->pending=t->reader=t->cancel_resolve=JS_UNDEFINED;
    JSValue caps[2];t->cancelled=JS_NewPromiseCapability(c,caps);
    if(JS_IsException(t->cancelled))goto fail;
    t->cancel_resolve=caps[0];JS_FreeValue(c,caps[1]);
    for(int i=0;i<count;i++){
        t->branch[i]=byte_stream_make(c,NULL);
        if(JS_IsException(t->branch[i]))goto fail;
        ByteStream *s=JS_GetOpaque(t->branch[i],byte_stream_class);
        s->pull=JS_NewCFunctionMagic(c,tee_pull,"pull",1,JS_CFUNC_generic_magic,i);
        s->cancel=JS_NewCFunctionMagic(c,tee_cancel,"cancel",1,JS_CFUNC_generic_magic,i);
        if(JS_IsException(s->pull)||JS_IsException(s->cancel))goto fail;
        s->controller=JS_NewObjectClass(c,pull_class);if(JS_IsException(s->controller))goto fail;
        PullController *ctl=js_mallocz(c,sizeof *ctl);if(!ctl)goto fail;
        JS_SetOpaque(s->controller,ctl);ctl->stream=JS_DupValue(c,t->branch[i]);
        s->source=JS_DupValue(c,obj);
    }
    t->reader=byte_lock(c,stream);
    if(JS_IsException(t->reader))goto fail;
    for(int i=0;i<count;i++){
        ByteStream *s=JS_GetOpaque(t->branch[i],byte_stream_class);
        JSValue begin=byte_then(c,settled(c,JS_UNDEFINED),byte_after,0,s->controller);
        if(JS_IsException(begin))goto fail;
        JS_FreeValue(c,begin);
    }
    for(int i=0;i<count;i++)out[i]=JS_DupValue(c,t->branch[i]);
    JS_FreeValue(c,obj);return 0;
fail:
    JS_FreeValue(c,obj);return -1;
}
static JSValue tee_method(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;(void)key;
    if(!JS_GetOpaque2(c,self,byte_stream_class))return JS_EXCEPTION;
    JSValue pair[2];
    if(tee_split(c,self,pair,2,0))return JS_EXCEPTION;
    JSValue out=JS_NewArray(c);
    for(int i=0;i<2;i++){
        if(JS_IsException(out))JS_FreeValue(c,pair[i]);
        else if(JS_DefinePropertyValueUint32(c,out,i,pair[i],JS_PROP_C_W_E)<0){
            JS_FreeValue(c,out);out=JS_EXCEPTION;
        }
    }
    return out;
}
static int tees_begin(JSContext *c){
    const JSClassDef def={.class_name="ReadableSourceSplit",.finalizer=tee_free,.gc_mark=tee_mark};
    JS_NewClassID(&tee_class);if(JS_NewClass(JS_GetRuntime(c),tee_class,&def))return -1;
    JSValue p=JS_GetClassProto(c,byte_stream_class);method(c,p,"tee",tee_method,0,0);JS_FreeValue(c,p);return 0;
}
#endif
