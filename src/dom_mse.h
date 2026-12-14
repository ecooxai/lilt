#ifndef LILT_DOM_MSE_H
#define LILT_DOM_MSE_H
#include "../media/mse/mse.h"
#include "../media/timeline/timeline.h"
/* Experimental muxed or paired-track mode for the worker. A MediaSource
 * URL is a realm-local handle. It is never accepted by the network client.
 * Chunks are copied immediately, processed at a queued job boundary and
 * exported as bounded deltas for one muxed or two separate tracks.
 * Final seals replay every byte. Native playback always awaits a click. */
typedef struct {
    JSValue buffer;
    int family,muxed,updating;
    unsigned generation;
    LiltMse *parser;
    GBytes *pending,*sealed;
    ScriptClip header;
    gsize scan_length;
    gboolean cached,known;
    LiltRanges available;
} MseTrack;
typedef struct {
    JSValue object,play_promise,play_handlers[2];
    int state,attached,issued,issued_ever,failed,sent;
    unsigned count,order[2],published,published_audio;
    MseTrack tracks[2]; /* video (possibly with sound), then optional audio */
    char url[396];
} MseState;
static MseState mse;
#include "dom_ranges.h"
static int playback_owns_src(int id){return mse.attached==id;}
/* Only a native click on a local page button can authorize starting a
 * validated in-document buffer. Host checks that event again before using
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
        if((playback[id].flags&PLAY_FRAME)&&!(playback[id].flags&PLAY_PAUSED)){
            page.media_action=MEDIA_PAUSE;page.media_seek_us=0;
        }
        return JS_UNDEFINED;
    }
    if(JS_IsObject(mse.play_promise))return JS_DupValue(c,mse.play_promise);
    const int progressive=page.progressive&&mse.state==1&&mse.published&&!mse.failed;
    if(!activation_available||(!progressive&&(mse.state!=2||!mse.sent)))
        return media_reject(c,"NotAllowedError","Use a visible playback control");
    mse.play_promise=JS_NewPromiseCapability(c,mse.play_handlers);
    if(JS_IsException(mse.play_promise))return JS_EXCEPTION;
    activation_available=0;page.media_action=MEDIA_START;page.media_seek_us=0;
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
    int slot=JS_VALUE_GET_INT(argv[2]);
    if(slot<0||slot>1)return JS_ThrowInternalError(c,"Invalid media task");
    MseTrack *track=&mse.tracks[slot];
    if(action==MS_ABORT)return mse_fire(c,track->buffer,"abort")||mse_fire(c,track->buffer,"updateend")?JS_EXCEPTION:JS_UNDEFINED;
    if(serial!=track->generation||!track->updating)return JS_UNDEFINED;
    if(mse_fire(c,track->buffer,"updatestart"))return JS_EXCEPTION;
    if(serial!=track->generation||!track->updating)return JS_UNDEFINED;
    gsize n=0;const guint8 *data=g_bytes_get_data(track->pending,&n);
    int accepted=lilt_mse_append(track->parser,data,n,NULL);
    g_clear_pointer(&track->pending,g_bytes_unref);track->updating=0;
    if(!accepted)mse.failed=1;
    else if(n){
        track->header.pieces[track->header.count++]=(uint32_t)n;
        track->header.bytes+=(uint32_t)n;
    }
    return mse_fire(c,track->buffer,accepted?"update":"error")||mse_fire(c,track->buffer,"updateend")?
        JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue mse_schedule(JSContext *c,int kind,unsigned slot){
    MseTrack *track=&mse.tracks[slot];
    JSValue args[3]={JS_NewInt32(c,kind),JS_NewInt32(c,(int)track->generation),JS_NewInt32(c,(int)slot)};
    return JS_EnqueueJob(c,mse_job,3,args)<0?JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue mse_clip_method(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    unsigned slot=0;
    while(slot<2&&(!mse.tracks[slot].parser||!identical(obj,mse.tracks[slot].buffer)))slot++;
    if(slot==2)return JS_ThrowTypeError(c,"Expected a SourceBuffer");
    MseTrack *track=&mse.tracks[slot];
    if(key==0)return JS_NewBool(c,track->updating);
    if(key==3)return ranges_snapshot(c,track_ranges(track));
    if(mse.state!=1||mse.failed||track->sealed)return throw_dom(c,"InvalidStateError","Source is not open");
    if(key==1){
        if(!track->updating)return JS_UNDEFINED;
        g_clear_pointer(&track->pending,g_bytes_unref);track->updating=0;track->generation++;
        return mse_schedule(c,MS_ABORT,slot);
    }
    if(track->updating)return throw_dom(c,"InvalidStateError","An update is already in progress");
    if(!argc||!JS_IsObject(argv[0]))return JS_ThrowTypeError(c,"Expected bytes");
    size_t ofs=0,n=0,step=0,size=0;
    int raw=JS_GetClassID(argv[0])==ab_class;
    JSValue backing=raw?JS_DupValue(c,argv[0]):codec_view(c,argv[0],&ofs,&n,&step);
    if(JS_IsException(backing))return JS_EXCEPTION;
    uint8_t *bytes=JS_GetArrayBuffer(c,&size,backing);if(raw)n=size;
    if(!bytes||ofs>size||n>size-ofs){
        JS_FreeValue(c,backing);return JS_ThrowTypeError(c,"Unsupported byte buffer");
    }
    /* Count data already queued on the other track as well as committed bytes. */
    size_t used=0,parts=0;
    for(unsigned i=0;i<2;i++){
        const MseTrack *t=&mse.tracks[i];
        used+=t->header.bytes;parts+=t->header.count;
        if(t->pending){used+=g_bytes_get_size(t->pending);parts++;}
    }
    if(used>SCRIPT_CLIP_MAX||n>SCRIPT_CLIP_MAX-used||parts>=SCRIPT_CLIP_PARTS){
        JS_FreeValue(c,backing);return throw_dom(c,"QuotaExceededError","Segmented video quota");
    }
    track->pending=g_bytes_new(bytes+ofs,n);JS_FreeValue(c,backing);
    track->updating=1;track->generation++;return mse_schedule(c,MS_UPDATE,slot);
}
static JSValue mse_type(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    (void)obj;
    if(!argc)return JS_ThrowTypeError(c,"A media type is required");
    size_t n=0;const char *type=JS_ToCStringLen(c,&n,argv[0]);if(!type)return JS_EXCEPTION;
    int ok=n>0&&n<=LILT_MSE_MAX_TYPE&&!memchr(type,0,n)&&lilt_mse_track_kind(type,NULL)!=0;
    int precise=ok&&strchr(type,';');
    /* canPlayType may say maybe for an undecorated container. SourceBuffer
     * creation must have a supported, explicit codec configuration. */
    if(!key&&!precise)ok=0;
    JS_FreeCString(c,type);
    return key?JS_NewString(c,ok?(precise?"probably":"maybe"):""):JS_NewBool(c,ok);
}
static JSValue mse_method(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    if(!identical(obj,mse.object))return JS_ThrowTypeError(c,"Expected MediaSource");
    if(key==0)return JS_NewString(c,mse.state==2?"ended":mse.state==1?"open":"closed");
    if(key==4){
        gint64 end=-1;
        for(unsigned i=0;i<mse.count;i++){
            const LiltRanges *r=track_ranges(&mse.tracks[mse.order[i]]);
            if(r&&r->count)end=MAX(end,r->ranges[r->count-1].end_us);
        }
        return JS_NewFloat64(c,end<0?NAN:(double)end/1000000.);
    }
    if(key==1){
        JSValue list=JS_NewArray(c);
        if(!JS_IsException(list))for(unsigned i=0;i<mse.count;i++){
            MseTrack *t=&mse.tracks[mse.order[i]];
            if(JS_DefinePropertyValueUint32(c,list,i,JS_DupValue(c,t->buffer),JS_PROP_C_W_E)<0){
                JS_FreeValue(c,list);return JS_EXCEPTION;
            }
        }
        return list;
    }
    if(mse.state!=1||mse.failed)return throw_dom(c,"InvalidStateError","Source is not ready");
    if(key==2){
        if(argc&&!JS_IsUndefined(argv[0]))return throw_dom(c,"NotSupportedError","Explicit errors are unavailable");
        if(!mse.tracks[0].parser)return throw_dom(c,"InvalidStateError","Missing video");
        for(int i=0;i<2;i++)if(mse.tracks[i].updating)return throw_dom(c,"InvalidStateError","An update is pending");
        for(int i=0;i<2;i++){
            MseTrack *t=&mse.tracks[i];
            if(!t->parser||t->sealed)continue;
            t->sealed=lilt_mse_end(t->parser,NULL);
            if(!t->sealed)return throw_dom(c,"InvalidStateError","Media input is incomplete");
        }
        mse.state=2;return mse_schedule(c,MS_END,0);
    }
    if(!argc)return JS_ThrowTypeError(c,"A type is required");
    size_t n=0;const char *type=JS_ToCStringLen(c,&n,argv[0]);if(!type)return JS_EXCEPTION;
    int muxed=0,family=(n>0&&n<=LILT_MSE_MAX_TYPE&&!memchr(type,0,n)&&strchr(type,';'))?
        lilt_mse_track_kind(type,&muxed):0;
    if(mse.state!=1||mse.failed||!family){
        JS_FreeCString(c,type);return throw_dom(c,"NotSupportedError","Unsupported media type");
    }
    unsigned slot=family<0?1:0;
    MseTrack *t=&mse.tracks[slot],*other=&mse.tracks[1-slot];
    if(t->parser||mse.count>=2){
        JS_FreeCString(c,type);return throw_dom(c,"QuotaExceededError","One video and one audio buffer per document");
    }
    if(other->parser&&(other->family!=-family||muxed||other->muxed)){
        JS_FreeCString(c,type);return throw_dom(c,"NotSupportedError","Use one container and separate tracks");
    }
    t->parser=lilt_mse_new(lilt_mse_container(family),NULL);memcpy(t->header.mime,type,n+1);
    JS_FreeCString(c,type);
    if(!t->parser)return throw_dom(c,"NotSupportedError","Cannot initialize media parser");
    t->family=family;t->muxed=muxed;t->header.node=(uint32_t)mse.attached;
    t->buffer=JS_NewObjectProto(c,sb_proto);
    if(JS_IsException(t->buffer)){mse.failed=1;return JS_EXCEPTION;}
    mse.order[mse.count++]=slot;
    return JS_DupValue(c,t->buffer);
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
    if(!accepted||mse.attached>=0||video_attached[id])
        return throw_dom(c,"NotSupportedError","Only a fresh in-document MediaSource may be assigned");
    mse.attached=id;return mse_schedule(c,MS_OPEN,0);
}
static JSValue video_attribute(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int op){
    static const char *names[]={"width","height","controls","playsinline"};
    int id=node_id(obj),key=op%100;
    if(id<0||strcmp(page.nodes[id].name,"video")||key<0||key>3)
        return JS_ThrowTypeError(c,"Expected a video");
    const char *name=names[key];
    if(op<100){
        const char *v=attr_value((unsigned)id,name);
        if(key>1)return JS_NewBool(c,v!=NULL);
        if(!v)return JS_NewInt32(c,0);
        v+=strspn(v," \t\r\n\f");if(*v=='+')++v;
        uint32_t x=0;
        while(*v>='0'&&*v<='9'){
            unsigned n=(unsigned)(*v++-'0');
            if(x>(UINT32_MAX-n)/10)return JS_NewInt32(c,0);
            x=x*10+n;
        }
        return JS_NewUint32(c,x);
    }
    if(!argc)return JS_ThrowTypeError(c,"Missing attribute value");
    char digits[16];const char *value="";
    if(key<2){
        uint32_t number=0;
        if(JS_ToUint32(c,&number,argv[0])<0)return JS_EXCEPTION;
        snprintf(digits,sizeof digits,"%u",number);value=digits;
    }else if(!JS_ToBool(c,argv[0]))value=NULL;
    if(write_attr(c,(unsigned)id,attr_lookup((unsigned)id,"",name),"",name,value))
        return JS_EXCEPTION;
    return JS_UNDEFINED;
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
static JSValue new_media_element(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int key){
    (void)target;
    if(key!=3)return JS_ThrowTypeError(c,"Use document.createElement");
    JSValue tag=JS_NewString(c,"audio");
    if(JS_IsException(tag))return JS_EXCEPTION;
    JSValue audio=create_element(c,ev_doc,1,&tag,0);
    JS_FreeValue(c,tag);
    if(JS_IsException(audio))return JS_EXCEPTION;
    JSValue src=argc?JS_ToString(c,argv[0]):JS_NewString(c,"");
    if(JS_IsException(src)||JS_SetPropertyStr(c,audio,"src",src)<0){
        JS_FreeValue(c,audio);return JS_EXCEPTION;
    }
    return audio;
}
static int media_interfaces(JSContext *c,JSValueConst global){
    const char *names[]={"HTMLMediaElement","HTMLVideoElement","HTMLAudioElement","Audio"};
    const char *constants[]={"NETWORK_EMPTY","NETWORK_IDLE","NETWORK_LOADING","NETWORK_NO_SOURCE",
        "HAVE_NOTHING","HAVE_METADATA","HAVE_CURRENT_DATA","HAVE_FUTURE_DATA","HAVE_ENOUGH_DATA"};
    media_proto=JS_NewObjectProto(c,proto_target);
    if(JS_IsException(media_proto))return -1;
    video_proto=JS_NewObjectProto(c,media_proto);audio_proto=JS_NewObjectProto(c,media_proto);
    if(JS_IsException(video_proto)||JS_IsException(audio_proto))return -1;
    media_properties(c,media_proto);
    media_getset(c,video_proto,"videoWidth",video_method,4,0);
    media_getset(c,video_proto,"videoHeight",video_method,5,0);
    media_getset(c,video_proto,"width",video_attribute,0,1);
    media_getset(c,video_proto,"height",video_attribute,1,1);
    media_getset(c,video_proto,"controls",video_attribute,2,1);
    media_getset(c,video_proto,"playsInline",video_attribute,3,1);
    for(int k=0;k<4;k++){
        JSValue proto=k==0?media_proto:k==1?video_proto:audio_proto;
        JSValue ctor=JS_NewCFunctionMagic(c,new_media_element,names[k],0,JS_CFUNC_constructor_magic,k);
        if(JS_IsException(ctor))return -1;
        if(k<3){
            if(JS_SetConstructor(c,ctor,proto)<0){JS_FreeValue(c,ctor);return -1;}
            web_label(c,global,proto,names[k]);
        }else if(JS_DefinePropertyValueStr(c,ctor,"prototype",JS_DupValue(c,proto),0)<0){
            JS_FreeValue(c,ctor);return -1;
        }
        if(k==0)for(int i=0;i<9;i++){
            media_number(c,proto,constants[i],i<4?i:i-4);
            media_number(c,ctor,constants[i],i<4?i:i-4);
        }
        if(JS_SetPropertyStr(c,global,names[k],ctor)<0)return -1;
    }
    return 0;
}
static int mse_begin(JSContext *c,JSValueConst global){
    mse.attached=-1;
    if(ranges_begin(c,global)||media_interfaces(c,global))return -1;
    if(!page.mse_allowed)return 0;
    ms_proto=JS_NewObjectProto(c,proto_target);sb_proto=JS_NewObjectProto(c,proto_target);
    JSValue ctor=JS_NewCFunctionMagic(c,mse_new,"MediaSource",0,JS_CFUNC_constructor_magic,0);
    JSValue buffer=JS_NewCFunctionMagic(c,mse_new,"SourceBuffer",0,JS_CFUNC_constructor_magic,1);
    if(JS_IsException(ctor)||JS_IsException(buffer)||JS_SetConstructor(c,ctor,ms_proto)<0||
       JS_SetConstructor(c,buffer,sb_proto)<0){JS_FreeValue(c,ctor);JS_FreeValue(c,buffer);return -1;}
    method(c,ctor,"isTypeSupported",mse_type,1,0);
    media_getset(c,ms_proto,"readyState",mse_method,0,0);
    media_getset(c,ms_proto,"duration",mse_method,4,0);
    media_getset(c,ms_proto,"sourceBuffers",mse_method,1,0);
    media_getset(c,ms_proto,"activeSourceBuffers",mse_method,1,0);
    method(c,ms_proto,"endOfStream",mse_method,0,2);
    method(c,ms_proto,"addSourceBuffer",mse_method,1,3);
    media_getset(c,sb_proto,"updating",mse_clip_method,0,0);
    media_getset(c,sb_proto,"buffered",mse_clip_method,3,0);
    method(c,sb_proto,"abort",mse_clip_method,0,1);
    method(c,sb_proto,"appendBuffer",mse_clip_method,1,2);
    method(c,url_ctor,"createObjectURL",mse_handle,1,0);method(c,url_ctor,"revokeObjectURL",mse_handle,1,1);
    JS_SetPropertyStr(c,global,"MediaSource",ctor);JS_SetPropertyStr(c,global,"SourceBuffer",buffer);
    return 0;
}
static void mse_stop(JSContext *c){
    JS_FreeValue(c,media_proto);JS_FreeValue(c,video_proto);JS_FreeValue(c,audio_proto);
    JS_FreeValue(c,mse.play_promise);
    for(int i=0;i<2;i++)JS_FreeValue(c,mse.play_handlers[i]);
    for(int i=0;i<2;i++){
        MseTrack *t=&mse.tracks[i];
        lilt_mse_free(t->parser);g_clear_pointer(&t->pending,g_bytes_unref);
        JS_FreeValue(c,t->buffer);
    }
    JS_FreeValue(c,mse.object);JS_FreeValue(c,ms_proto);JS_FreeValue(c,sb_proto);
}
static void mse_prepare(ScriptPage *out){
    out->clip=(ScriptClip){0};out->audio=(ScriptClip){0};
    out->prefix_bytes=out->prefix_offset=out->audio_offset=out->audio_bytes=0;
    /* A detached script-owned video must never select an unrelated native
     * control. Keep bytes private until it is part of the visible document. */
    if(mse.attached<0||!connected((unsigned)mse.attached))return;
    MseTrack *t=&mse.tracks[0],*a=&mse.tracks[1];
    int single=mse.count==1&&t->muxed;
    int pair=mse.count==2&&t->header.bytes&&a->header.bytes;
    if(page.progressive&&!mse.failed&&!mse.sent&&mse.attached>=0&&mse.state==1&&
       (single||pair)&&(t->header.bytes>mse.published||a->header.bytes>mse.published_audio)){
        out->clip=t->header;out->prefix_offset=mse.published;
        out->prefix_bytes=t->header.bytes-mse.published;
        if(pair){
            out->audio=a->header;out->audio_offset=mse.published_audio;
            out->audio_bytes=a->header.bytes-mse.published_audio;
        }
    }else if(!mse.sent&&mse.state==2&&mse.attached>=0&&t->sealed){
        out->clip=t->header;
        if(a->sealed)out->audio=a->header;
    }
}
static int mse_send_delta(MseTrack *t,unsigned *published,uint32_t total,uint32_t offset,uint32_t bytes){
    if(!total)return offset||bytes?-1:0;
    gsize n=0;const guint8 *src=lilt_mse_prefix(t->parser,&n);
    if(!src||n!=total||offset!=*published||n!=offset+bytes)return -1;
    if(bytes&&transfer((void *)(src+offset),bytes,1))return -1;
    *published=(unsigned)n;return 0;
}
static int mse_send(const ScriptPage *out){
    if(!out->clip.bytes)return 0;
    if(mse.sent)return -1;
    if(out->prefix_bytes||out->audio_bytes){
        if(mse_send_delta(&mse.tracks[0],&mse.published,out->clip.bytes,out->prefix_offset,out->prefix_bytes))return -1;
        return mse_send_delta(&mse.tracks[1],&mse.published_audio,out->audio.bytes,out->audio_offset,out->audio_bytes);
    }
    mse.sent=1;
    for(int i=0;i<2;i++){
        MseTrack *t=&mse.tracks[i];uint32_t size=i?out->audio.bytes:out->clip.bytes;
        if(!size)continue;
        if(!t->sealed||g_bytes_get_size(t->sealed)!=size)return -1;
        int rc=transfer((void *)g_bytes_get_data(t->sealed,NULL),size,1);
        g_clear_pointer(&t->sealed,g_bytes_unref);
        if(rc)return rc;
    }
    return 0;
}
#endif
