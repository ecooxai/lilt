#ifndef LILT_FETCH_TASK_H
#define LILT_FETCH_TASK_H
#include "fetch_wire.h"
#include <strings.h>
/* The worker never opens a socket. Only a separately compiled, synthetic-
 * origin test uses this transport. No filesystem or privileged operations. */
typedef struct {
    JSValue resolve,reject,signal;
    Xhr *xhr;
    unsigned epoch,order;
    TrialQuery query;
} FetchTask;
static FetchTask fetch_tasks[TRIAL_OPERATIONS+TRIAL_RANGES];
/* Fetch responses are consumed sequentially, then copied into an immutable
 * Response stream. Don't retain every maximum-size payload in the task list. */
static TrialResult fetch_reply;
static unsigned fetch_count,fetch_next,fetch_sent,broker_order,fetch_windows,fetch_normal;
/* XHR shares the existing GET queue, resource budget, host destination
 * checks, CSP, CORS and redirect enforcement. No custom headers, upload,
 * cookies, file loads or additional sockets in this synthetic fixture. */
static int xhr_enqueue(JSContext *c,Xhr *x){
    HttpFields *h=JS_GetOpaque(x->headers,headers_class);
    if(!h||h->fields.count||x->credentials||!x->method_get||
       fetch_normal>=TRIAL_OPERATIONS||fetch_count>=TRIAL_OPERATIONS+TRIAL_RANGES)return 0;
    size_t n;const char *url=JS_ToCStringLen(c,&n,x->address);if(!url)return -1;
    if(!n||n>=TRIAL_URL||memchr(url,0,n)||strpbrk(url,"\\\r\n\t")){
        JS_FreeCString(c,url);return 0;
    }
    FetchTask *f=fetch_tasks+fetch_count++;
    f->signal=f->resolve=f->reject=JS_UNDEFINED;
    f->xhr=x;f->epoch=x->epoch;f->order=++broker_order;fetch_normal++;
    f->query=(TrialQuery){.abi=SCRIPT_ABI,.document_id=page.document_id,.kind=TRIAL_GET,.id=fetch_count,.cors=1};
    memcpy(f->query.target,url,n+1);JS_FreeCString(c,url);return 1;
}
static int range_number(const char **at,uint32_t *value){
    const char *p=*at;
    if(*p<'0'||*p>'9')return 0;
    uint32_t n=0;
    do{
        n=n*10+(unsigned)(*p++-'0');
        if(n>=TRIAL_TOTAL)return 0;
    }while(*p>='0'&&*p<='9');
    *value=n;*at=p;return 1;
}
static int range_value(const char *s,uint32_t *first,uint32_t *last){
    if(!s||strncasecmp(s,"bytes=",6))return 0;
    s+=6;
    return range_number(&s,first)&&*s++=='-'&&range_number(&s,last)&&!*s&&trial_range_ok(*first,*last);
}
static void fetch_end(JSContext *c){
    for(unsigned i=0;i<fetch_count;i++){
        FetchTask *f=&fetch_tasks[i];
        JS_FreeValue(c,f->resolve);JS_FreeValue(c,f->reject);JS_FreeValue(c,f->signal);
    }
}
static JSValue fetch_error(JSContext *c,const char *message){
    JS_ThrowTypeError(c,"%s",message);
    return JS_GetException(c);
}
static JSValue fetch_get(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)mode;
    if(fetch_count>=TRIAL_OPERATIONS+TRIAL_RANGES)
        return media_promise(c,fetch_error(c,"Request limit reached"),1);
    JSValue request=request_new(c,JS_UNDEFINED,argc,argv,0);
    if(JS_IsException(request))return media_promise(c,JS_GetException(c),1);
    WebRequest *q=JS_GetOpaque(request,request_class);
    WebResponse *entity=JS_GetOpaque(q->entity,response_class);
    HttpFields *headers=JS_GetOpaque(entity->headers,headers_class);
    WebSignal *signal=JS_GetOpaque(q->signal,signal_class);
    if(signal->aborted){
        JSValue rejected=media_promise(c,JS_DupValue(c,signal->reason),1);
        JS_FreeValue(c,request);return rejected;
    }
    /* The fixture wire cannot express cookies, arbitrary headers, unsafe methods,
     * custom integrity, cache modes or redirect policies. Reject, don't
     * pretend an unsupported option modified resource loading. */
    size_t n=0,hash=0;
    const char *target=JS_ToCStringLen(c,&n,entity->url);
    const char *verb=target?JS_ToCString(c,q->method):NULL;
    const char *integrity=verb?JS_ToCStringLen(c,&hash,q->integrity):NULL;
    int converted=integrity!=NULL;
    uint32_t first=0,last=0;
    int partial=headers->fields.count==1&&range_value(headers_find(headers,"range"),&first,&last);
    int room=partial?fetch_windows<TRIAL_RANGES:(!headers->fields.count&&fetch_normal<TRIAL_OPERATIONS);
    int ok=converted&&n&&n<TRIAL_URL&&!memchr(target,'\0',n)&&!strpbrk(target,"\\\r\n\t")&&
        !strcmp(verb,"GET")&&!hash&&room&&JS_IsNull(entity->stream)&&
        strcmp(q->mode,"no-cors")&&strcmp(q->credentials,"include")&&!q->keep&&
        !strcmp(q->cache,"default")&&!strcmp(q->redirect,"follow");
    JS_FreeCString(c,verb);JS_FreeCString(c,integrity);
    if(!ok){
        JS_FreeCString(c,target);JS_FreeValue(c,request);
        return media_promise(c,converted?fetch_error(c,"Unsupported private GET options"):JS_GetException(c),1);
    }
    JSValue callbacks[2],promise=JS_NewPromiseCapability(c,callbacks);
    if(!JS_IsException(promise)){
        FetchTask *f=&fetch_tasks[fetch_count++];
        f->order=++broker_order;
        f->resolve=callbacks[0];f->reject=callbacks[1];f->signal=JS_DupValue(c,q->signal);
        if(partial)fetch_windows++;else fetch_normal++;
        f->query=(TrialQuery){.abi=SCRIPT_ABI,.document_id=page.document_id,
            .kind=partial?TRIAL_RANGE:TRIAL_GET,.id=fetch_count,.first=first,.last=last,
            .cors=!strcmp(q->mode,"cors")};
        memcpy(f->query.target,target,n+1);
    }
    JS_FreeCString(c,target);JS_FreeValue(c,request);return promise;
}
/* Wire results share the same immutable, bounded body as Response().
 * Only the sealed host result supplies URL, type and status. */
static JSValue fetch_response(JSContext *c,FetchTask *task){
    TrialResult *wire=&fetch_reply;
    JSValue obj=response_object(c,JS_UNDEFINED);
    if(JS_IsException(obj))return obj;
    WebResponse *r=JS_GetOpaque(obj,response_class);
    r->kind=wire->cors?"cors":"basic";r->redirected=wire->redirected;r->status=wire->status;
    JS_FreeValue(c,r->url);r->url=JS_NewString(c,wire->url);
    if(JS_IsException(r->url))goto fail;
    r->headers=headers_make(c,JS_UNDEFINED,JS_UNDEFINED,HD_RESPONSE);
    if(JS_IsException(r->headers))goto fail;
    HttpFields *h=JS_GetOpaque(r->headers,headers_class);
    if(headers_ascii(c,h,"content-type",wire->mime))goto fail;
    if(wire->kind==TRIAL_RANGE){
        char value[96],length[24];
        uint32_t start=task->query.first;
        snprintf(value,sizeof value,"bytes %u-%u/%u",start,start+wire->bytes-1,wire->total);
        snprintf(length,sizeof length,"%u",wire->bytes);
        if(headers_ascii(c,h,"content-range",value)||headers_ascii(c,h,"content-length",length)||
           (*wire->etag&&headers_ascii(c,h,"etag",wire->etag)))goto fail;
    }
    h->guard=HD_IMMUTABLE;
    if(r->status!=204&&r->status!=205&&r->status!=304){
        Payload *buf=NULL;
        if(payload_append(c,&buf,wire->data,wire->bytes))goto fail;
        r->stream=byte_stream_make(c,buf);
        payload_drop(JS_GetRuntime(c),buf);if(JS_IsException(r->stream))goto fail;
    }
    return obj;
fail:
    JS_FreeValue(c,obj);return JS_EXCEPTION;
}
#include "dynamic_script.h"
/* Preserve submission order across the two broker operations. Each operation
 * and its immediate microtasks completes before choosing the next. This is a
 * deterministic bounded turn, not a claim of concurrent network scheduling.
 * At DOMContentLoaded service through the last queued script; a data-only
 * tail is not itself a load-event blocker. */
static int broker_drain(JSContext *c,JSRuntime *rt,unsigned step,int all){
    while(dynamic_head<dynamic_tail||(all&&fetch_next<fetch_count)){
        if(dynamic_head<dynamic_tail&&
           (fetch_next==fetch_count||dynamic_queue[dynamic_head].order<fetch_tasks[fetch_next].order)){
            if(dynamic_load(c,rt,step,&dynamic_queue[dynamic_head++]))return -1;
            continue;
        }
        unsigned i=fetch_next++;
        FetchTask *task=&fetch_tasks[i];TrialResult *r=&fetch_reply;
        /* Recheck after microtasks: cancellation before dispatch must not
         * spend a host wire ID or allow a request to leave the sandbox. */
        if(task->xhr&&!xhr_current(task->xhr,task->epoch))continue;
        WebSignal *signal=task->xhr?NULL:JS_GetOpaque(task->signal,signal_class);
        if(!task->xhr&&signal->aborted){
            JSValue output=JS_Call(c,task->reject,JS_UNDEFINED,1,&signal->reason);
            if(JS_IsException(output))return -1;
            JS_FreeValue(c,output);
            if(jobs(c,rt)||interrupt(rt,NULL))return -1;
            continue;
        }
        task->query.step=step;task->query.id=++fetch_sent;
        if(transfer(&task->query,sizeof task->query,1)||transfer(r,offsetof(TrialResult,data),0))return -1;
        int partial=task->query.kind==TRIAL_RANGE;
        if(r->abi!=SCRIPT_ABI||r->kind!=task->query.kind||r->id!=fetch_sent||r->step!=step||r->document_id!=page.document_id||
           r->bytes>(partial?TRIAL_WINDOW:TRIAL_RESOURCE)||r->status>599||r->redirected>1||r->cors>task->query.cors||
           (r->status&&r->status<200)||(!r->status&&(r->bytes||r->total))||(!partial&&r->total)||
           !memchr(r->mime,0,sizeof r->mime)||!memchr(r->url,0,sizeof r->url)||
           !memchr(r->etag,0,sizeof r->etag)||(!partial&&*r->etag))return -1;
        if(partial&&r->status){
            uint32_t first=task->query.first,last=task->query.last;
            if(r->status!=206||r->cors||r->total>TRIAL_TOTAL||first>=r->total||
               r->bytes!=MIN(last+1,r->total)-first)return -1;
        }
        if(r->bytes&&transfer(r->data,r->bytes,0))return -1;
        r->data[r->bytes]=0;
        if(clock_gettime(CLOCK_MONOTONIC,&start))return -1;
        if(task->xhr){
            if(xhr_deliver(c,task->xhr,task->epoch,r->status,r->url,r->mime,
                           (const uint8_t *)r->data,r->bytes)||jobs(c,rt)||interrupt(rt,NULL))return -1;
            continue;
        }
        JSValue result=r->status?fetch_response(c,task):fetch_error(c,"Fetch denied or unavailable");
        if(JS_IsException(result))return -1;
        JSValue output=JS_Call(c,r->status?task->resolve:task->reject,JS_UNDEFINED,1,&result);
        JS_FreeValue(c,result);
        if(JS_IsException(output))return -1;
        JS_FreeValue(c,output);
        if(jobs(c,rt)||interrupt(rt,NULL))return -1;
    }
    return 0;
}
static int fetch_drain(JSContext *c,JSRuntime *rt,unsigned step){
    if(broker_drain(c,rt,step,1))return -1;
    /* Every event batch is explicitly terminated before the DOM frame.
     * The request quota is per document, not refreshed by actions. */
    TrialQuery done={.step=step,.abi=SCRIPT_ABI,.id=fetch_sent+1,.kind=TRIAL_END,.document_id=page.document_id};
    return transfer(&done,sizeof done,1);
}
#endif
