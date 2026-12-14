#ifndef LILT_DOM_TIMER_H
#define LILT_DOM_TIMER_H

/* The script worker never sleeps on an arbitrary host timer. It reports
 * one bounded delay. GTK may send a wake-up for the current page only.
 * IDs are monotonically allocated; a callback can safely clear itself,
 * occupy the freed slot, or cancel a later callback in the same batch. */
enum { TIMEOUT_FN=1, INTERVAL_FN, FRAME_FN, ABORT_FN, TIMER_CAP=32, TIMER_ARGC=4, TIMER_BATCH=8 };
typedef struct {
    int id,kind,delay,argc;
    int64_t due;
    JSValue fn,args[TIMER_ARGC];
} RealmTimer;
static RealmTimer pending_timers[TIMER_CAP];
static int issued_timer;
static int64_t clock_origin;
static int64_t now_ticks(void){
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts))return 0;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static void timer_release(JSContext *c,RealmTimer *t){
    if(!t->id)return;
    JS_FreeValue(c,t->fn);
    for(int i=0;i<t->argc;i++)JS_FreeValue(c,t->args[i]);
    t->id=0;
}
static void timers_end(JSContext *c){
    for(int i=0;i<TIMER_CAP;i++)timer_release(c,&pending_timers[i]);
}
static JSValue timer_create_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int kind){
    (void)self;
    if(argc<1||!JS_IsFunction(c,argv[0]))return JS_ThrowTypeError(c,"callback expected");
    int32_t delay=0;
    if(kind!=FRAME_FN&&argc>1&&JS_ToInt32(c,&delay,argv[1]))return JS_EXCEPTION;
    if(kind!=FRAME_FN&&argc>TIMER_ARGC+2)return JS_ThrowRangeError(c,"too many timer arguments");
    if(issued_timer>=1000000)return JS_ThrowRangeError(c,"timer ID limit");
    delay=kind==FRAME_FN?16:delay<4?4:delay>SCRIPT_MAX_WAIT?SCRIPT_MAX_WAIT:delay;
    for(int i=0;i<TIMER_CAP;i++){
        RealmTimer *t=&pending_timers[i];
        if(t->id)continue;
        *t=(RealmTimer){.id=++issued_timer,.kind=kind,.delay=delay,.due=now_ticks()+delay,
                       .argc=kind==FRAME_FN||argc<2?0:argc-2,.fn=JS_DupValue(c,argv[0])};
        for(int k=0;k<t->argc;k++)t->args[k]=JS_DupValue(c,argv[k+2]);
        return JS_NewInt32(c,t->id);
    }
    return JS_ThrowRangeError(c,"too many concurrent timers");
}
/* Use the realm scheduler, not a page-callable timeout ID or an OS thread. */
static JSValue signal_timeout(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)self;(void)key;
    if(!argc)return JS_ThrowTypeError(c,"Expected a timeout");
    double ms;if(JS_ToFloat64(c,&ms,argv[0])<0)return JS_EXCEPTION;
    ms=trunc(ms);
    if(!isfinite(ms)||ms<0||ms>=0x1p64)return JS_ThrowTypeError(c,"Invalid timeout");
    if(issued_timer>=1000000)return JS_ThrowRangeError(c,"Timer ID limit");
    for(int i=0;i<TIMER_CAP;i++){
        RealmTimer *t=&pending_timers[i];if(t->id)continue;
        JSValue obj=signal_make(c,JS_UNDEFINED);if(JS_IsException(obj))return obj;
        int64_t now=now_ticks();
        int64_t due=ms>=(double)(INT64_MAX-now)?INT64_MAX:now+(int64_t)ms;
        *t=(RealmTimer){.id=++issued_timer,.kind=ABORT_FN,.due=due,.fn=JS_DupValue(c,obj)};
        return obj;
    }
    return JS_ThrowRangeError(c,"Too many concurrent timers");
}
static JSValue timer_clear_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int kind){
    (void)self;
    int32_t id=0;
    if(argc&&JS_ToInt32(c,&id,argv[0]))return JS_EXCEPTION;
    for(int i=0;i<TIMER_CAP;i++){
        RealmTimer *t=&pending_timers[i];
        if(t->kind!=ABORT_FN&&id==t->id&&(kind==FRAME_FN)==(t->kind==FRAME_FN))timer_release(c,t);
    }
    return JS_UNDEFINED;
}
static JSValue now_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)argc;(void)argv;(void)mode;
    return JS_NewFloat64(c,(double)(now_ticks()-clock_origin));
}
static uint32_t timers_delay(void){
    int64_t now=now_ticks(),delay=0;
    for(int i=0;i<TIMER_CAP;i++){
        const RealmTimer *t=&pending_timers[i];
        if(!t->id)continue;
        int64_t dt=t->due>now?t->due-now:1;
        if(!delay||dt<delay)delay=dt;
    }
    return (uint32_t)(delay>SCRIPT_MAX_WAIT?SCRIPT_MAX_WAIT:delay);
}
static int timers_fire(JSContext *c,JSRuntime *rt){
    int last=issued_timer;
    int64_t now=now_ticks();
    for(int n=0;n<TIMER_BATCH;n++){
        RealmTimer *first=NULL;
        for(int i=0;i<TIMER_CAP;i++){
            RealmTimer *t=&pending_timers[i];
            if(!t->id||t->id>last||t->due>now)continue;
            if(!first||t->due<first->due||(t->due==first->due&&t->id<first->id))first=t;
        }
        if(!first)break;
        /* Retain all JS references even if the callback cancels this timer. */
        RealmTimer run=*first;
        run.fn=JS_DupValue(c,first->fn);
        for(int i=0;i<run.argc;i++)run.args[i]=JS_DupValue(c,first->args[i]);
        if(first->kind==INTERVAL_FN)first->due=now+first->delay;
        else timer_release(c,first);
        if(run.kind==FRAME_FN){run.argc=1;run.args[0]=JS_NewFloat64(c,(double)(now-clock_origin));}
        JSValue result;
        if(run.kind==ABORT_FN){
            JSValue err=exception_value(c,"TimeoutError","The operation timed out");
            result=JS_IsException(err)?JS_EXCEPTION:signal_abort(c,run.fn,err);
            JS_FreeValue(c,err);
        }else{
            JSValue global=JS_GetGlobalObject(c);
            result=JS_Call(c,run.fn,global,run.argc,run.args);
            JS_FreeValue(c,global);
        }
        int failed=JS_IsException(result);
        JS_FreeValue(c,result);timer_release(c,&run);
        if((failed&&report_pending(c,page.address)<0)||jobs(c,rt)||interrupt(rt,NULL))return -1;
    }
    return 0;
}
static int timers_begin(JSContext *c,JSValue global){
    clock_origin=now_ticks();
    method(c,global,"setTimeout",timer_create_js,1,TIMEOUT_FN);
    method(c,global,"setInterval",timer_create_js,1,INTERVAL_FN);
    method(c,global,"requestAnimationFrame",timer_create_js,1,FRAME_FN);
    method(c,global,"clearTimeout",timer_clear_js,1,TIMEOUT_FN);
    method(c,global,"clearInterval",timer_clear_js,1,INTERVAL_FN);
    method(c,global,"cancelAnimationFrame",timer_clear_js,1,FRAME_FN);
    JSValue performance=JS_NewObject(c);
    if(JS_IsException(performance))return -1;
    method(c,performance,"now",now_js,0,0);
    return JS_SetPropertyStr(c,global,"performance",performance)<0;
}
#endif
