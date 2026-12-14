#ifndef LILT_DOM_RANGES_H
#define LILT_DOM_RANGES_H
/* A browser-owned immutable snapshot; JS cannot replace the timestamp
 * data or bypass the bounds check by editing its own properties. */
typedef struct {
    unsigned count;
    LiltTimeRange intervals[];
} RangeSnapshot;
static JSClassID range_class;
static void range_free(JSRuntime *rt,JSValue self){
    js_free_rt(rt,JS_GetOpaque(self,range_class));
}
static JSValue range_method(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    RangeSnapshot *s=JS_GetOpaque2(c,self,range_class);if(!s)return JS_EXCEPTION;
    if(!key)return JS_NewUint32(c,s->count);
    if(!argc)return JS_ThrowTypeError(c,"TimeRanges needs an index");
    uint32_t i;
    if(JS_ToUint32(c,&i,argv[0])<0)return JS_EXCEPTION;
    if(i>=s->count)return throw_dom(c,"IndexSizeError","No range at this index");
    const LiltTimeRange *t=&s->intervals[i];
    return JS_NewFloat64(c,(double)(key==1?t->start_us:t->end_us)/1000000.);
}
static JSValue range_constructor(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)self;(void)argc;(void)argv;(void)key;
    return JS_ThrowTypeError(c,"TimeRanges cannot be constructed directly");
}
static int ranges_begin(JSContext *c,JSValueConst global){
    JSClassDef definition={.class_name="TimeRanges",.finalizer=range_free};
    JS_NewClassID(&range_class);
    if(JS_NewClass(JS_GetRuntime(c),range_class,&definition))return -1;
    JSValue proto=JS_NewObject(c),ctor=JS_NewCFunctionMagic(c,range_constructor,
        "TimeRanges",0,JS_CFUNC_constructor_magic,0);
    if(JS_IsException(proto)||JS_IsException(ctor)||JS_SetConstructor(c,ctor,proto)<0){
        JS_FreeValue(c,proto);JS_FreeValue(c,ctor);return -1;
    }
    web_label(c,global,proto,"TimeRanges");
    media_getset(c,proto,"length",range_method,0,0);
    method(c,proto,"start",range_method,1,1);method(c,proto,"end",range_method,1,2);
    JS_SetClassProto(c,range_class,proto);
    return JS_SetPropertyStr(c,global,"TimeRanges",ctor)<0?-1:0;
}
static JSValue ranges_snapshot(JSContext *c,const LiltRanges *list){
    unsigned count=list?list->count:0;
    if(count>LILT_TIMELINE_MAX_RANGES)return JS_ThrowRangeError(c,"Time range limit");
    JSValue object=JS_NewObjectClass(c,range_class);if(JS_IsException(object))return object;
    size_t bytes=sizeof(LiltTimeRange)*count;
    RangeSnapshot *snap=js_malloc(c,sizeof *snap+bytes);
    if(!snap){JS_FreeValue(c,object);return JS_EXCEPTION;}
    snap->count=count;
    if(count)memcpy(snap->intervals,list->ranges,bytes);
    JS_SetOpaque(object,snap);
    return object;
}
static JSValue video_ranges(JSContext *c,int64_t until){
    if(until<=0)return ranges_snapshot(c,NULL);
    LiltRanges playable={.count=1,.ranges={{0,until}}};
    return ranges_snapshot(c,&playable);
}
static const LiltRanges *track_ranges(MseTrack *t){
    if(!t->parser||mse.failed)return NULL;
    size_t length=0;
    const guint8 *data=t->sealed?g_bytes_get_data(t->sealed,&length):lilt_mse_prefix(t->parser,&length);
    if(!t->cached||t->scan_length!=length){
        /* Prefixes are strictly append-only. Inspect at most once per new
         * accepted length, never on a timer or repeated read. */
        LiltTimeline state={0};
        t->cached=1;t->scan_length=length;
        t->known=lilt_timeline_scan(data,length,&state);
        t->available=t->known?state.buffered:(LiltRanges){0};
    }
    return t->known?&t->available:NULL;
}
static JSValue mse_buffered(JSContext *c,int id,int64_t fallback){
    if(!page.mse_allowed||mse.attached!=id||!mse.count)return video_ranges(c,fallback);
    const LiltRanges *first=track_ranges(&mse.tracks[mse.order[0]]);
    if(!first)return video_ranges(c,fallback);
    if(mse.count==1)return ranges_snapshot(c,first);
    const LiltRanges *second=track_ranges(&mse.tracks[mse.order[1]]);
    LiltRanges joint={0};
    if(!second||!lilt_ranges_intersect(first,second,&joint))return video_ranges(c,fallback);
    return ranges_snapshot(c,&joint);
}
/* Record only confirmed playback movement. A seek, stall or other
 * discontinuity is not a played interval. Ranges are kept sorted, merging
 * adjacent and overlapping playback, and bounded per element. */
static LiltRanges played_intervals[NODES];
static JSValue played_snapshot(JSContext *c,int id){
    return ranges_snapshot(c,&played_intervals[id]);
}
static void played_update(unsigned id,const ScriptPlayback *old,const ScriptPlayback *now){
    LiltRanges *r=&played_intervals[id];
    if(!(now->flags&PLAY_FRAME)){r->count=0;return;}
    if(!(old->flags&PLAY_FRAME)||(old->flags&(PLAY_PAUSED|PLAY_SEEKING|PLAY_WAITING|PLAY_ENDED|PLAY_ERROR))||
       (now->flags&(PLAY_SEEKING|PLAY_ERROR))||now->pts_us<=old->pts_us)return;
    gint64 lo=old->pts_us,hi=now->pts_us;
    guint a=0;
    while(a<r->count&&r->ranges[a].end_us<lo)a++;
    guint b=a;
    while(b<r->count&&r->ranges[b].start_us<=hi){
        lo=MIN(lo,r->ranges[b].start_us);hi=MAX(hi,r->ranges[b].end_us);b++;
    }
    if(b==a&&r->count==LILT_TIMELINE_MAX_RANGES)return;
    memmove(r->ranges+a+1,r->ranges+b,(r->count-b)*sizeof(r->ranges[0]));
    r->ranges[a]=(LiltTimeRange){lo,hi};
    r->count=r->count-(b-a)+1;
}
#endif
