#ifndef LILT_DOM_INPUT_H
#define LILT_DOM_INPUT_H

/* Document-local synthetic sources. This file lives inside the isolated VM:
 * it receives at most three validated bits from the native UI, never an
 * OS device, selected file, path, credential, descriptor or permission API.
 * Source state and track identity are held in C, never in page properties. */
enum { INPUT_STREAMS=12, INPUT_SAMPLES=64, BOX_W=320, BOX_H=180, AUDIO_FRAMES=480 };
typedef struct {
    JSValue object;
    int source,live,enabled;
} InputTrack;
typedef struct {
    JSValue object;
    InputTrack tracks[2];
} InputStream;
static InputStream streams[INPUT_STREAMS];
static int stream_count,grant_bits;
static JSValue media_devices;
static int video_attached[NODES],video_paused[NODES];
/* Independent of the virtual input tracks. Only the browser can publish
 * a decoded clock or start an output device. */
static ScriptPlayback playback[NODES];
static int playback_owns_src(int id);
static int activation_available;
static JSValue request_playback(JSContext *c,int id,int pause);

static JSValue media_promise(JSContext *c,JSValue value,int rejected){
    if(JS_IsException(value))return JS_EXCEPTION;
    JSValue callbacks[2],promise=JS_NewPromiseCapability(c,callbacks);
    if(JS_IsException(promise)){JS_FreeValue(c,value);return JS_EXCEPTION;}
    JSValue out=JS_Call(c,callbacks[!!rejected],JS_UNDEFINED,1,&value);
    JS_FreeValue(c,value);JS_FreeValue(c,callbacks[0]);JS_FreeValue(c,callbacks[1]);
    if(JS_IsException(out)){JS_FreeValue(c,promise);return JS_EXCEPTION;}
    JS_FreeValue(c,out);return promise;
}
static JSValue media_reject(JSContext *c,const char *reason,const char *detail){
    return media_promise(c,exception_value(c,reason,detail),1);
}
static void media_getset(JSContext *c,JSValue obj,const char *key,JSCFunctionMagic *fn,int index,int writable){
    JSAtom name=JS_NewAtom(c,key);
    JSValue get=JS_NewCFunctionMagic(c,fn,key,0,JS_CFUNC_generic_magic,index);
    JSValue set=writable?JS_NewCFunctionMagic(c,fn,key,1,JS_CFUNC_generic_magic,index+100):JS_UNDEFINED;
    JS_DefinePropertyGetSet(c,obj,name,get,set,JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,name);
}
static int media_number(JSContext *c,JSValue object,const char *key,int n){
    return JS_DefinePropertyValueStr(c,object,key,JS_NewInt32(c,n),JS_PROP_ENUMERABLE);
}
static int stream_idx(JSValueConst obj){
    for(int i=0;i<stream_count;i++)if(identical(streams[i].object,obj))return i;
    return -1;
}
static InputTrack *find_track(JSValueConst obj){
    for(int i=0;i<stream_count;i++)for(int j=0;j<2;j++)
        if(identical(streams[i].tracks[j].object,obj))return &streams[i].tracks[j];
    return NULL;
}
static JSValue track_method(JSContext *c,JSValueConst obj,int argc,JSValueConst *args,int key){
    InputTrack *track=find_track(obj);
    if(!track)return JS_ThrowTypeError(c,"Expected a virtual track");
    switch(key){
        case 0:return JS_NewString(c,track->live?"live":"ended");
        case 1:return JS_NewBool(c,track->enabled);
        case 101:if(argc>0)track->enabled=JS_ToBool(c,args[0]);return JS_UNDEFINED;
        case 2:track->live=0;return JS_UNDEFINED;
        default:break;
    }
    JSValue spec=JS_NewObject(c);
    if(track->source==SOURCE_SILENCE){
        media_number(c,spec,"sampleRate",48000);media_number(c,spec,"sampleSize",16);
        media_number(c,spec,"channelCount",1);setstr(c,spec,"deviceId","virtual-audio");
    }else{
        media_number(c,spec,"width",BOX_W);media_number(c,spec,"height",BOX_H);
        media_number(c,spec,"frameRate",24);setstr(c,spec,"deviceId","virtual-video");
    }
    return spec;
}
static JSValue stream_method(JSContext *c,JSValueConst obj,int argc,JSValueConst *args,int key){
    (void)argc;(void)args;
    int i=stream_idx(obj);if(i<0)return JS_ThrowTypeError(c,"Expected a virtual stream");
    InputTrack *t=streams[i].tracks;
    if(key==3)return JS_NewBool(c,t[0].live||t[1].live);
    JSValue tracks=JS_NewArray(c);int at=0;
    for(int k=0;k<2;k++)if(t[k].source&&(!key||key==k+1))
        JS_SetPropertyUint32(c,tracks,at++,JS_DupValue(c,t[k].object));
    return tracks;
}
static void build_track(JSContext *c,InputTrack *t,int source){
    JSValue obj=t->object=JS_NewObjectProto(c,proto_target);
    t->source=source;t->live=1;t->enabled=1;
    int audio=source==SOURCE_SILENCE;char id[32];
    snprintf(id,sizeof id,"lilt-%s-%d",audio?"a":"v",stream_count);
    setstr(c,obj,"id",id);setstr(c,obj,"kind",audio?"audio":"video");
    setstr(c,obj,"label",audio?"Virtual silence":source==SOURCE_BLUE?"Virtual blue":"Virtual black");
    JS_DefinePropertyValueStr(c,obj,"muted",JS_FALSE,JS_PROP_ENUMERABLE);
    media_getset(c,obj,"readyState",track_method,0,0);
    media_getset(c,obj,"enabled",track_method,1,1);
    method(c,obj,"stop",track_method,0,2);method(c,obj,"getSettings",track_method,0,3);
}
static JSValue media_request(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    if(!identical(self,media_devices))return JS_ThrowTypeError(c,"Expected mediaDevices");
    if(mode==2)return media_reject(c,"NotAllowedError","Desktop capture is unavailable");
    if(mode==1){
        JSValue result=JS_NewArray(c);int at=0;
        for(int k=0;k<2;k++){
            if(!(grant_bits&(k?SOURCE_SILENCE:SOURCE_VIDEO)))continue;
            JSValue source=JS_NewObject(c);
            setstr(c,source,"kind",k?"audioinput":"videoinput");
            setstr(c,source,"label",k?"Virtual silence":(grant_bits&SOURCE_BLUE)?"Virtual blue":"Virtual black");
            setstr(c,source,"deviceId",k?"virtual-audio":"virtual-video");setstr(c,source,"groupId","");
            JS_SetPropertyUint32(c,result,at++,source);
        }
        return media_promise(c,result,0);
    }
    int audio=0,video=0;
    if(argc&&JS_IsObject(argv[0])){
        JSValue option=JS_GetPropertyStr(c,argv[0],"audio");
        if(JS_IsException(option))return JS_EXCEPTION;
        audio=JS_ToBool(c,option);int complex=JS_IsObject(option);JS_FreeValue(c,option);
        option=JS_GetPropertyStr(c,argv[0],"video");if(JS_IsException(option))return JS_EXCEPTION;
        video=JS_ToBool(c,option);complex|=JS_IsObject(option);JS_FreeValue(c,option);
        if(complex)return media_reject(c,"NotSupportedError","This preview supports boolean constraints only");
    }
    if(!video&&!audio){
        JS_ThrowTypeError(c,"Select a virtual source");return media_promise(c,JS_GetException(c),1);
    }
    if((audio&&!(grant_bits&SOURCE_SILENCE))||(video&&!(grant_bits&SOURCE_VIDEO)))
        return media_reject(c,"NotAllowedError","Allow virtual input for this page in Lilt settings");
    if(stream_count>=INPUT_STREAMS)return media_reject(c,"QuotaExceededError","Local stream limit reached");
    InputStream *s=&streams[stream_count++];
    JSValue obj=s->object=JS_NewObjectProto(c,proto_target);
    if(JS_IsException(obj))return JS_EXCEPTION;
    char id[32];snprintf(id,sizeof id,"lilt-stream-%d",stream_count);setstr(c,obj,"id",id);
    if(video)build_track(c,&s->tracks[0],grant_bits&SOURCE_VIDEO);
    if(audio)build_track(c,&s->tracks[1],SOURCE_SILENCE);
    method(c,obj,"getTracks",stream_method,0,0);
    method(c,obj,"getVideoTracks",stream_method,0,1);
    method(c,obj,"getAudioTracks",stream_method,0,2);
    media_getset(c,obj,"active",stream_method,3,0);
    return media_promise(c,JS_DupValue(c,obj),0);
}
/* The <video> element is rendered by the host. Pass the color enum only.
 * Even a faulty worker can't cause a host-side device open. */
static int video_source(int id){
    int k=video_attached[id]-1;if(k<0||k>=stream_count||video_paused[id])return 0;
    InputTrack *video=&streams[k].tracks[0];
    if(!video->live||!(video->source&grant_bits))return 0;
    return video->enabled?video->source:SOURCE_BLACK;
}
/* TimeRanges snapshots describe actual decoded data, not downloaded bytes.
 * The prefix player is append-only: its one contiguous range starts at 0. */
static JSValue range_edge(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int edge,JSValue *data){
    (void)self;
    if(!argc)return JS_ThrowTypeError(c,"TimeRanges needs an index");
    uint32_t index;if(JS_ToUint32(c,&index,argv[0])<0)return JS_EXCEPTION;
    if(index||JS_IsUndefined(data[0]))return throw_dom(c,"IndexSizeError","No range at this index");
    return edge?JS_DupValue(c,data[0]):JS_NewInt32(c,0);
}
static JSValue video_ranges(JSContext *c,int64_t until){
    JSValue result=JS_NewObject(c);if(JS_IsException(result))return result;
    JSValue end=until>0?JS_NewFloat64(c,(double)until/1000000.):JS_UNDEFINED;
    int bad=media_number(c,result,"length",until>0)<0;
    for(int i=0;i<2&&!bad;i++){
        JSValue fn=JS_NewCFunctionData(c,range_edge,1,i,1,&end);
        bad=JS_IsException(fn)||JS_DefinePropertyValueStr(c,result,i?"end":"start",fn,JS_PROP_ENUMERABLE)<0;
    }
    JS_FreeValue(c,end);
    if(bad){JS_FreeValue(c,result);return JS_EXCEPTION;}
    return result;
}
static JSValue video_method(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    int id=node_id(self);
    if(id<0||strcmp(page.nodes[id].name,"video"))return JS_ThrowTypeError(c,"Expected a video");
    int k=video_attached[id]-1;
    ScriptPlayback *p=&playback[id];
    int active=(p->flags&PLAY_FRAME)&&k<0;
    if(k<0)switch(key){
        case 1:return JS_NewBool(c,!active||(p->flags&PLAY_PAUSED));
        case 2:
            if(active&&!(p->flags&PLAY_PAUSED))return media_promise(c,JS_UNDEFINED,0);
            if(playback_owns_src(id))return request_playback(c,id,0);
            if(active)return media_reject(c,"NotAllowedError","Use the visible video controls");
            break;
        case 3:
            if(playback_owns_src(id))return request_playback(c,id,1);
            return JS_UNDEFINED;
        case 4:return JS_NewUint32(c,p->width);
        case 5:return JS_NewUint32(c,p->height);
    }
    switch(key){
        case 0:return k<0?JS_NULL:JS_DupValue(c,streams[k].object);
        case 100:{
            if(!argc||JS_IsNull(argv[0])||JS_IsUndefined(argv[0]))video_attached[id]=0;
            else {
                if(playback_owns_src(id)||active)
                    return throw_dom(c,"InvalidStateError","The video already has a media source");
                int at=stream_idx(argv[0]);
                if(at<0)return JS_ThrowTypeError(c,"Expected a virtual stream");
                video_attached[id]=at+1;
            }
            video_paused[id]=1;return JS_UNDEFINED;
        }
        case 1:return JS_NewBool(c,video_paused[id]||k<0);
        case 2:
            if(k<0||!streams[k].tracks[0].live)
                return media_reject(c,"NotSupportedError","No active virtual video source");
            video_paused[id]=0;
            return media_promise(c,JS_UNDEFINED,0);
        case 3:video_paused[id]=1;return JS_UNDEFINED;
        case 4:case 5:return JS_NewInt32(c,k<0||!streams[k].tracks[0].live?0:key==4?BOX_W:BOX_H);
        case 106:{
            double time;
            if(!argc)return JS_ThrowTypeError(c,"Expected a media time");
            if(JS_ToFloat64(c,&time,argv[0])<0)return JS_EXCEPTION;
            if(!isfinite(time))return JS_ThrowTypeError(c,"Expected a finite media time");
            if(!active||!(p->flags&PLAY_PROGRESSIVE)||!playback_owns_src(id))
                return throw_dom(c,"InvalidStateError","No active progressive source");
            if((page.media_action&&page.media_action!=MEDIA_SEEK)||time>60)
                return throw_dom(c,"InvalidStateError","Seek outside the available session");
            page.media_action=MEDIA_SEEK;page.media_seek_us=(int64_t)(fmax(0,time)*1000000.+.5);
            return JS_UNDEFINED;
        }
        case 6:return JS_NewFloat64(c,active?p->pts_us/1000000.0:0);
        case 7:return JS_NewFloat64(c,active&&p->duration_us>0?p->duration_us/1000000.0:NAN);
        case 8:return JS_NewBool(c,active&&(p->flags&PLAY_ENDED));
        case 9:
            if(active&&(p->flags&PLAY_PROGRESSIVE)&&!(p->flags&PLAY_ENDED))
                return JS_NewInt32(c,(p->flags&(PLAY_SEEKING|PLAY_WAITING))?2:3);
            return JS_NewInt32(c,(active||video_source(id))?4:0);
        case 10:return JS_NewBool(c,(p->flags&PLAY_MUTED)||!active);
        case 11:return JS_NewBool(c,p->flags&PLAY_SEEKING);
        case 12:return JS_NewInt32(c,(p->flags&PLAY_ERROR)?3:(active||video_source(id))?1:0);
        case 13:case 14:return video_ranges(c,active?p->buffered_us:0);
    }
    return JS_UNDEFINED;
}
static void media_video(JSContext *c,JSValue obj){
    media_getset(c,obj,"srcObject",video_method,0,1);
    media_getset(c,obj,"paused",video_method,1,0);
    media_getset(c,obj,"videoWidth",video_method,4,0);
    media_getset(c,obj,"videoHeight",video_method,5,0);
    const char *props[]={"currentTime","duration","ended","readyState","muted","seeking","networkState","buffered","seekable"};
    for(int i=0;i<9;i++)media_getset(c,obj,props[i],video_method,i+6,i==0);
    method(c,obj,"play",video_method,0,2);
    method(c,obj,"pause",video_method,0,3);
}
static int media_set_flags(JSContext *c,int flags){
    if((flags&~SOURCE_ALL)||(flags&SOURCE_VIDEO)==SOURCE_VIDEO)return -1;
    if(flags==grant_bits)return 0;
    grant_bits=flags;
    for(int i=0;i<stream_count;i++)for(int k=0;k<2;k++){
        InputTrack *t=&streams[i].tracks[k];
        if(!t->live||(t->source&grant_bits))continue;
        t->live=0;
        JSValue ev=new_event(c,"ended",0,0,0,0);
        if(JS_IsException(ev))return -1;
        JSValue result=dispatch(c,t->object,ev);
        JS_FreeValue(c,ev);if(JS_IsException(result))return -1;
        JS_FreeValue(c,result);
    }
    JSValue ev=new_event(c,"devicechange",0,0,0,0);
    if(JS_IsException(ev))return -1;
    JSValue result=dispatch(c,media_devices,ev);
    JS_FreeValue(c,ev);if(JS_IsException(result))return -1;
    JS_FreeValue(c,result);return 0;
}
/* A small pull-based processor: typed-array reads for RGBA and mono s16.
 * One outstanding reader per processor, bounded reads per local session.
 * No host buffers cross this boundary in either direction. */
typedef struct {JSValue readable,reader;InputTrack *track;int locked,closed;} InputReader;
typedef struct {JSValue object;int channels,source,closed;} InputSample;
static InputReader readers[INPUT_STREAMS*2];
static InputSample samples[INPUT_SAMPLES];
static int reader_count,sample_count;
static struct timespec source_clock;
static JSValue sample_function(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    InputSample *sample=NULL;
    for(int k=0;k<sample_count;k++)if(identical(samples[k].object,self)){sample=&samples[k];break;}
    if(!sample)return JS_ThrowTypeError(c,"Unknown sample");
    if(key==0){sample->closed=1;return JS_UNDEFINED;}
    if(sample->closed)return throw_dom(c,"InvalidStateError","Sample closed");
    int audio=sample->channels!=0;
    size_t size=audio?AUDIO_FRAMES*2u:BOX_W*BOX_H*4u;
    if(key==1)return JS_NewInt32(c,(int)size);
    if(!argc)return JS_ThrowTypeError(c,"Expected a destination view");
    size_t offset=0,length=0,step=0,bytes=0;
    JSValue buffer=JS_GetTypedArrayBuffer(c,argv[0],&offset,&length,&step);
    if(JS_IsException(buffer))return JS_EXCEPTION;
    uint8_t *target=JS_GetArrayBuffer(c,&bytes,buffer);
    if(!target||length<size||offset>bytes||size>bytes-offset){
        JS_FreeValue(c,buffer);return JS_ThrowRangeError(c,"Insufficient destination");
    }
    target+=offset;
    if(audio)memset(target,0,size);
    else for(size_t i=0;i<size;i+=4){
        target[i]=target[i+1]=0;target[i+2]=sample->source==SOURCE_BLUE?255:0;target[i+3]=255;
    }
    JS_FreeValue(c,buffer);
    if(audio)return JS_UNDEFINED;
    JSValue layouts=JS_NewArray(c),plane=JS_NewObject(c);
    media_number(c,plane,"offset",0);media_number(c,plane,"stride",BOX_W*4);
    JS_SetPropertyUint32(c,layouts,0,plane);
    return media_promise(c,layouts,0);
}
static JSValue read_sample(JSContext *c,InputTrack *track){
    InputSample *sample=&samples[sample_count++];
    int audio=track->source==SOURCE_SILENCE;
    sample->channels=audio;sample->source=track->enabled?track->source:SOURCE_BLACK;
    JSValue obj=sample->object=JS_NewObject(c);
    if(JS_IsException(obj))return JS_EXCEPTION;
    struct timespec clock={0};clock_gettime(CLOCK_MONOTONIC,&clock);
    double stamp=(double)(clock.tv_sec-source_clock.tv_sec)*1e6+(clock.tv_nsec-source_clock.tv_nsec)/1000.;
    JS_DefinePropertyValueStr(c,obj,"timestamp",JS_NewFloat64(c,stamp),JS_PROP_ENUMERABLE);
    if(audio){
        setstr(c,obj,"format","s16");
        media_number(c,obj,"sampleRate",48000);media_number(c,obj,"numberOfFrames",AUDIO_FRAMES);
        media_number(c,obj,"numberOfChannels",1);media_number(c,obj,"duration",10000);
    }else{
        setstr(c,obj,"format","RGBA");
        media_number(c,obj,"codedWidth",BOX_W);media_number(c,obj,"codedHeight",BOX_H);
        media_number(c,obj,"displayWidth",BOX_W);media_number(c,obj,"displayHeight",BOX_H);
    }
    method(c,obj,"close",sample_function,0,0);method(c,obj,"allocationSize",sample_function,0,1);
    method(c,obj,"copyTo",sample_function,1,2);
    return JS_DupValue(c,obj);
}
static JSValue input_read(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;
    InputReader *r=NULL;
    for(int k=0;k<reader_count;k++){
        if(identical(key==0?readers[k].readable:readers[k].reader,self)){r=&readers[k];break;}
    }
    if(!r)return JS_ThrowTypeError(c,"Invalid reader");
    if(key==0){
        if(r->locked)return JS_ThrowTypeError(c,"Reader locked");
        r->locked=1;r->reader=JS_NewObject(c);
        if(JS_IsException(r->reader))return JS_EXCEPTION;
        method(c,r->reader,"read",input_read,0,1);
        method(c,r->reader,"releaseLock",input_read,0,2);
        method(c,r->reader,"cancel",input_read,0,3);
        return JS_DupValue(c,r->reader);
    }
    if(!r->locked)return JS_ThrowTypeError(c,"Reader released");
    if(key==2){r->locked=0;JS_FreeValue(c,r->reader);r->reader=JS_UNDEFINED;return JS_UNDEFINED;}
    if(key==3){r->closed=1;return media_promise(c,JS_UNDEFINED,0);}
    int done=r->closed||!r->track->live;
    if(!done&&sample_count>=INPUT_SAMPLES)return media_reject(c,"QuotaExceededError","Sample budget reached");
    JSValue data=done?JS_UNDEFINED:read_sample(c,r->track);
    if(JS_IsException(data))return JS_EXCEPTION;
    JSValue result=JS_NewObject(c);
    JS_DefinePropertyValueStr(c,result,"done",JS_NewBool(c,done),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,result,"value",data,JS_PROP_ENUMERABLE);
    return media_promise(c,result,0);
}
static JSValue processor_ctor(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)self;(void)key;
    if(!argc||!JS_IsObject(argv[0]))return JS_ThrowTypeError(c,"Missing options");
    JSValue value=JS_GetPropertyStr(c,argv[0],"track");if(JS_IsException(value))return JS_EXCEPTION;
    InputTrack *track=find_track(value);JS_FreeValue(c,value);
    if(!track||!track->live)return JS_ThrowTypeError(c,"Expected a live virtual track");
    if(reader_count>=INPUT_STREAMS*2)return throw_dom(c,"QuotaExceededError","Processor limit reached");
    InputReader *r=&readers[reader_count++];r->track=track;
    JSValue obj=JS_NewObject(c);
    r->readable=JS_NewObject(c);
    if(JS_IsException(r->readable)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    method(c,r->readable,"getReader",input_read,0,0);
    JS_DefinePropertyValueStr(c,obj,"readable",JS_DupValue(c,r->readable),JS_PROP_ENUMERABLE);
    return obj;
}
static int input_init(JSContext *c,JSValue global,JSValue navigator){
    source_clock=start;
    media_devices=JS_NewObjectProto(c,proto_target);
    if(JS_IsException(media_devices))return -1;
    method(c,media_devices,"getUserMedia",media_request,1,0);
    method(c,media_devices,"enumerateDevices",media_request,0,1);
    method(c,media_devices,"getDisplayMedia",media_request,1,2);
    if(JS_DefinePropertyValueStr(c,navigator,"mediaDevices",JS_DupValue(c,media_devices),JS_PROP_ENUMERABLE)<0)return -1;
    JSValue ctor=JS_NewCFunctionMagic(c,processor_ctor,"MediaStreamTrackProcessor",1,JS_CFUNC_constructor_magic,0);
    return JS_SetPropertyStr(c,global,"MediaStreamTrackProcessor",ctor)<0;
}
static void input_end(JSContext *c){
    for(int i=0;i<sample_count;i++)JS_FreeValue(c,samples[i].object);
    for(int i=0;i<reader_count;i++){
        JS_FreeValue(c,readers[i].reader);JS_FreeValue(c,readers[i].readable);
    }
    for(int i=0;i<stream_count;i++){
        for(int j=0;j<2;j++)JS_FreeValue(c,streams[i].tracks[j].object);
        JS_FreeValue(c,streams[i].object);
    }
    JS_FreeValue(c,media_devices);
}
#endif
