#ifndef LILT_DOM_MSE_H
#define LILT_DOM_MSE_H
#include "../media/mse/mse.h"
/* Experimental one-muxed-buffer mode for the isolated worker. A MediaSource
 * URL is a realm-local handle. It is never accepted by the network client.
 * Chunks are copied immediately, processed at a queued job boundary and
 * exported only after endOfStream. Native playback always awaits a click. */
typedef struct {
    JSValue object,buffer,play_promise,play_handlers[2];
    int state,attached,issued,issued_ever,updating,failed,sent;
    unsigned generation;
    char url[396];
    LiltMse *parser;
    GBytes *pending,*sealed;
    ScriptClip header;
} MseState;
static MseState mse;
static int playback_owns_src(int id){return mse.attached==id;}
/* Only a native click on a local page button can authorize starting a
 * completed in-document buffer. Host checks that event again before using
 * the request. play() settles on decoded playback, not message enqueue. */
static int finish_play(JSContext *c,int failed){
    if(!JS_IsObject(mse.play_promise))return 0;
    JSValue reason=failed?exception_value(c,"AbortError","Playback was interrupted"):JS_UNDEFINED;
    JSValue result=JS_Call(c,mse.play_handlers[!!failed],JS_UNDEFINED,1,&reason);
    JS_FreeValue(c,reason);JS_FreeValue(c,mse.play_promise);mse.play_promise=JS_UNDEFINED;
    for(int i=0;i<2;i++){JS_FreeValue(c,mse.play_handlers[i]);mse.play_handlers[i]=JS_UNDEFINED;}
    if(JS_IsException(result))return -1;
    JS_FreeValue(c,result);return 0;
}
static JSValue request_playback(JSContext *c,int id,int pause){
    if(pause){
        if(page.media_action==MEDIA_START){
            page.media_action=MEDIA_NONE;
            return finish_play(c,1)<0?JS_EXCEPTION:JS_UNDEFINED;
        }
        if((playback[id].flags&PLAY_FRAME)&&!(playback[id].flags&PLAY_PAUSED))page.media_action=MEDIA_PAUSE;
        return JS_UNDEFINED;
    }
    if(JS_IsObject(mse.play_promise))return JS_DupValue(c,mse.play_promise);
    if(!activation_available||mse.state!=2||!mse.sent)
        return media_reject(c,"NotAllowedError","Use a visible playback control");
    mse.play_promise=JS_NewPromiseCapability(c,mse.play_handlers);
    if(JS_IsException(mse.play_promise))return JS_EXCEPTION;
    activation_available=0;page.media_action=MEDIA_START;
    return JS_DupValue(c,mse.play_promise);
}
static JSValue ms_proto,sb_proto;
static int mse_fire(JSContext *c,JSValue target,const char *name){
    JSValue event=new_event(c,name,0,0,0,0);if(JS_IsException(event))return -1;
    JSValue result=dispatch(c,target,event);JS_FreeValue(c,event);
    int ok=!JS_IsException(result);JS_FreeValue(c,result);return ok?0:-1;
}
enum { MS_OPEN=1,MS_UPDATE,MS_END,MS_ABORT };
static JSValue mse_job(JSContext *c,int argc,JSValueConst *argv){
    (void)argc;
    int action=JS_VALUE_GET_INT(argv[0]);unsigned serial=(unsigned)JS_VALUE_GET_INT(argv[1]);
    if(action==MS_OPEN){
        if(mse.attached<0||mse.state)return JS_UNDEFINED;
        mse.state=1;
        return mse_fire(c,mse.object,"sourceopen")?JS_EXCEPTION:JS_UNDEFINED;
    }
    if(action==MS_END)return mse_fire(c,mse.object,"sourceended")?JS_EXCEPTION:JS_UNDEFINED;
    if(action==MS_ABORT)return mse_fire(c,mse.buffer,"abort")||mse_fire(c,mse.buffer,"updateend")?JS_EXCEPTION:JS_UNDEFINED;
    if(serial!=mse.generation||!mse.updating)return JS_UNDEFINED;
    if(mse_fire(c,mse.buffer,"updatestart"))return JS_EXCEPTION;
    if(serial!=mse.generation||!mse.updating)return JS_UNDEFINED;
    gsize n=0;const guint8 *data=g_bytes_get_data(mse.pending,&n);
    int accepted=lilt_mse_append(mse.parser,data,n,NULL);
    g_clear_pointer(&mse.pending,g_bytes_unref);mse.updating=0;
    if(!accepted)mse.failed=1;
    else if(n){
        mse.header.pieces[mse.header.count++]=(uint32_t)n;
        mse.header.bytes+=(uint32_t)n;
    }
    return mse_fire(c,mse.buffer,accepted?"update":"error")||mse_fire(c,mse.buffer,"updateend")?
        JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue mse_schedule(JSContext *c,int kind){
    JSValue args[2]={JS_NewInt32(c,kind),JS_NewInt32(c,(int)mse.generation)};
    return JS_EnqueueJob(c,mse_job,2,args)<0?JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue mse_clip_method(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    if(!identical(obj,mse.buffer))return JS_ThrowTypeError(c,"Expected a SourceBuffer");
    if(key==0)return JS_NewBool(c,mse.updating);
    if(mse.state!=1||mse.failed)return throw_dom(c,"InvalidStateError","Source is not open");
    if(key==1){
        if(!mse.updating)return JS_UNDEFINED;
        g_clear_pointer(&mse.pending,g_bytes_unref);mse.updating=0;mse.generation++;
        return mse_schedule(c,MS_ABORT);
    }
    if(mse.updating)return throw_dom(c,"InvalidStateError","An update is already in progress");
    if(!argc||!JS_IsObject(argv[0]))return JS_ThrowTypeError(c,"Expected bytes");
    size_t ofs=0,n=0,step=0,size=0;
    int raw=JS_GetClassID(argv[0])==ab_class;
    JSValue backing=raw?JS_DupValue(c,argv[0]):JS_GetTypedArrayBuffer(c,argv[0],&ofs,&n,&step);
    if(JS_IsException(backing))return JS_EXCEPTION;
    uint8_t *bytes=JS_GetArrayBuffer(c,&size,backing);if(raw)n=size;
    if(!bytes||ofs>size||n>size-ofs){
        JS_FreeValue(c,backing);return JS_ThrowTypeError(c,"Unsupported byte buffer");
    }
    if(n>SCRIPT_CLIP_MAX-mse.header.bytes||mse.header.count>=SCRIPT_CLIP_PARTS){
        JS_FreeValue(c,backing);return throw_dom(c,"QuotaExceededError","Segmented video quota");
    }
    mse.pending=g_bytes_new(bytes+ofs,n);JS_FreeValue(c,backing);
    mse.updating=1;mse.generation++;return mse_schedule(c,MS_UPDATE);
}
static JSValue mse_type(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    (void)obj;
    if(!argc)return JS_ThrowTypeError(c,"A media type is required");
    size_t n=0;const char *type=JS_ToCStringLen(c,&n,argv[0]);if(!type)return JS_EXCEPTION;
    int ok=n>0&&n<=LILT_MSE_MAX_TYPE&&!memchr(type,0,n)&&lilt_mse_type_ok(type);
    int precise=ok&&strchr(type,';');
    JS_FreeCString(c,type);
    return key?JS_NewString(c,ok?(precise?"probably":"maybe"):""):JS_NewBool(c,ok);
}
static JSValue mse_method(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    if(!identical(obj,mse.object))return JS_ThrowTypeError(c,"Expected MediaSource");
    if(key==0)return JS_NewString(c,mse.state==2?"ended":mse.state==1?"open":"closed");
    if(key==1){
        JSValue list=JS_NewArray(c);
        if(!JS_IsException(list)&&JS_IsObject(mse.buffer))
            JS_DefinePropertyValueUint32(c,list,0,JS_DupValue(c,mse.buffer),JS_PROP_C_W_E);
        return list;
    }
    if(mse.state!=1||mse.updating||mse.failed)return throw_dom(c,"InvalidStateError","Source is not ready");
    if(key==2){
        if(argc&&!JS_IsUndefined(argv[0]))return throw_dom(c,"NotSupportedError","Explicit errors are unavailable");
        if(!mse.parser)return throw_dom(c,"InvalidStateError","Missing a source buffer");
        mse.sealed=lilt_mse_end(mse.parser,NULL);
        if(!mse.sealed)return throw_dom(c,"InvalidStateError","Media input is incomplete");
        mse.state=2;return mse_schedule(c,MS_END);
    }
    if(!argc)return JS_ThrowTypeError(c,"A type is required");
    if(mse.parser)return throw_dom(c,"QuotaExceededError","One multiplexed source buffer per document");
    size_t n=0;const char *type=JS_ToCStringLen(c,&n,argv[0]);if(!type)return JS_EXCEPTION;
    if(mse.state!=1||mse.parser||!n||n>LILT_MSE_MAX_TYPE||memchr(type,0,n)||!lilt_mse_type_ok(type)){
        JS_FreeCString(c,type);return throw_dom(c,"NotSupportedError","Unsupported media type");
    }
    mse.parser=lilt_mse_new(type,NULL);memcpy(mse.header.mime,type,n+1);
    JS_FreeCString(c,type);
    if(!mse.parser)return throw_dom(c,"NotSupportedError","Cannot initialize the media parser");
    mse.buffer=JS_NewObjectProto(c,sb_proto);
    return JS_DupValue(c,mse.buffer);
}
static JSValue mse_handle(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    (void)obj;
    if(!argc)return JS_ThrowTypeError(c,"Expected an object URL");
    if(key){
        const char *v=JS_ToCString(c,argv[0]);if(!v)return JS_EXCEPTION;
        if(!strcmp(v,mse.url))mse.issued=0;
        JS_FreeCString(c,v);return JS_UNDEFINED;
    }
    if(!JS_IsObject(mse.object)||!identical(argv[0],mse.object))
        return JS_ThrowTypeError(c,"Expected an in-document MediaSource");
    if(mse.issued_ever)return throw_dom(c,"QuotaExceededError","One object URL per document");
    snprintf(mse.url,sizeof mse.url,"blob:%s/media-%llu",page.origin,(unsigned long long)page.document_id);
    mse.issued=mse.issued_ever=1;return JS_NewString(c,mse.url);
}
static JSValue mse_src(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    int id=node_id(obj);
    if(id<0||strcmp(page.nodes[id].name,"video"))return JS_ThrowTypeError(c,"Expected a video");
    if(key==0){
        if(mse.attached==id)return JS_NewString(c,mse.url);
        for(unsigned i=0;i<EXTRA_ATTRS;i++){
            JAttr *a=&page.nodes[id].attrs[i];
            if(a->present&&!strcmp(a->name,"src"))return JS_NewString(c,a->value);
        }
        return JS_NewString(c,"");
    }
    if(!argc)return JS_ThrowTypeError(c,"Missing URL");
    size_t len=0;const char *v=JS_ToCStringLen(c,&len,argv[0]);if(!v)return JS_EXCEPTION;
    int accepted=mse.issued&&len==strlen(mse.url)&&!memcmp(v,mse.url,len);
    JS_FreeCString(c,v);
    if(!accepted||mse.attached>=0||page.nodes[id].index==ORIGINAL_ROOT||video_attached[id])
        return throw_dom(c,"NotSupportedError","Only a fresh in-document MediaSource may be assigned");
    mse.attached=id;mse.header.node=page.nodes[id].index;return mse_schedule(c,MS_OPEN);
}
static void mse_element(JSContext *c,JSValue obj){
    if(!page.mse_allowed)return;
    media_getset(c,obj,"src",mse_src,0,1);
    media_getset(c,obj,"currentSrc",mse_src,0,0);
    method(c,obj,"canPlayType",mse_type,1,1);
}
static JSValue mse_new(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    (void)obj;(void)argc;(void)argv;
    if(key)return JS_ThrowTypeError(c,"Use addSourceBuffer");
    if(JS_IsObject(mse.object))return throw_dom(c,"QuotaExceededError","One MediaSource per document");
    mse.object=JS_NewObjectProto(c,ms_proto);
    return JS_DupValue(c,mse.object);
}
static int mse_begin(JSContext *c,JSValueConst global){
    mse.attached=-1;
    if(!page.mse_allowed)return 0;
    ms_proto=JS_NewObjectProto(c,proto_target);sb_proto=JS_NewObjectProto(c,proto_target);
    JSValue ctor=JS_NewCFunctionMagic(c,mse_new,"MediaSource",0,JS_CFUNC_constructor_magic,0);
    JSValue buffer=JS_NewCFunctionMagic(c,mse_new,"SourceBuffer",0,JS_CFUNC_constructor_magic,1);
    if(JS_IsException(ctor)||JS_IsException(buffer)||JS_SetConstructor(c,ctor,ms_proto)<0||
       JS_SetConstructor(c,buffer,sb_proto)<0){JS_FreeValue(c,ctor);JS_FreeValue(c,buffer);return -1;}
    method(c,ctor,"isTypeSupported",mse_type,1,0);
    media_getset(c,ms_proto,"readyState",mse_method,0,0);
    media_getset(c,ms_proto,"sourceBuffers",mse_method,1,0);
    media_getset(c,ms_proto,"activeSourceBuffers",mse_method,1,0);
    method(c,ms_proto,"endOfStream",mse_method,0,2);
    method(c,ms_proto,"addSourceBuffer",mse_method,1,3);
    media_getset(c,sb_proto,"updating",mse_clip_method,0,0);
    method(c,sb_proto,"abort",mse_clip_method,0,1);
    method(c,sb_proto,"appendBuffer",mse_clip_method,1,2);
    method(c,url_ctor,"createObjectURL",mse_handle,1,0);method(c,url_ctor,"revokeObjectURL",mse_handle,1,1);
    JS_SetPropertyStr(c,global,"MediaSource",ctor);JS_SetPropertyStr(c,global,"SourceBuffer",buffer);
    return 0;
}
static void mse_stop(JSContext *c){
    JS_FreeValue(c,mse.play_promise);
    for(int i=0;i<2;i++)JS_FreeValue(c,mse.play_handlers[i]);
    lilt_mse_free(mse.parser);g_clear_pointer(&mse.pending,g_bytes_unref);
    JS_FreeValue(c,mse.object);JS_FreeValue(c,mse.buffer);JS_FreeValue(c,ms_proto);JS_FreeValue(c,sb_proto);
}
static void mse_prepare(ScriptPage *out){
    out->clip=(ScriptClip){0};
    if(mse.sealed&&!mse.sent&&mse.state==2&&mse.attached>=0)out->clip=mse.header;
}
static int mse_send(const ScriptPage *out){
    if(!out->clip.bytes)return 0;
    if(!mse.sealed||mse.sent||g_bytes_get_size(mse.sealed)!=out->clip.bytes)return -1;
    const void *p=g_bytes_get_data(mse.sealed,NULL);
    int rc=transfer((void *)p,out->clip.bytes,1);
    mse.sent=1;g_clear_pointer(&mse.sealed,g_bytes_unref);return rc;
}
#endif
