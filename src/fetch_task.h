#ifndef LILT_FETCH_TASK_H
#define LILT_FETCH_TASK_H
#include "fetch_wire.h"
#include <strings.h>
/* The worker never opens a socket. Only a separately compiled, synthetic-
 * origin test uses this transport. No filesystem or privileged operations. */
typedef struct {
    JSValue resolve,reject;
    TrialQuery query;
    TrialResult result;
} FetchTask;
static FetchTask fetch_tasks[TRIAL_OPERATIONS];
static unsigned fetch_count;
static int transport_closed;
static void fetch_end(JSContext *c){
    for(unsigned i=0;i<fetch_count;i++){
        FetchTask *f=&fetch_tasks[i];
        JS_FreeValue(c,f->resolve);JS_FreeValue(c,f->reject);
    }
}
static JSValue fetch_error(JSContext *c,const char *message){
    JS_ThrowTypeError(c,"%s",message);
    return JS_GetException(c);
}
static JSValue fetch_get(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)mode;
    if(!argc||!JS_IsString(argv[0])||(argc>1&&!JS_IsUndefined(argv[1])))
        return media_promise(c,fetch_error(c,"Only credential-free GET is available"),1);
    if(transport_closed||fetch_count>=TRIAL_OPERATIONS)
        return media_promise(c,fetch_error(c,"Request limit reached"),1);
    size_t n=0;const char *target=JS_ToCStringLen(c,&n,argv[0]);
    if(!target)return JS_EXCEPTION;
    if(!n||n>=TRIAL_URL||memchr(target,'\0',n)||strpbrk(target,"\\\r\n\t")){
        JS_FreeCString(c,target);
        return media_promise(c,fetch_error(c,"Invalid URL"),1);
    }
    JSValue callbacks[2],promise=JS_NewPromiseCapability(c,callbacks);
    if(!JS_IsException(promise)){
        FetchTask *f=&fetch_tasks[fetch_count++];
        f->resolve=callbacks[0];f->reject=callbacks[1];
        f->query=(TrialQuery){.abi=SCRIPT_ABI,.document_id=page.document_id,.kind=TRIAL_GET,.id=fetch_count};
        memcpy(f->query.target,target,n+1);
    }
    JS_FreeCString(c,target);return promise;
}
/* Wire results share the same immutable, bounded body as Response().
 * Only the sealed host result supplies URL, type and status. */
static JSValue fetch_response(JSContext *c,FetchTask *task){
    TrialResult *wire=&task->result;
    JSValue obj=response_object(c,JS_UNDEFINED);
    if(JS_IsException(obj))return obj;
    WebResponse *r=JS_GetOpaque(obj,response_class);
    r->kind="basic";r->redirected=wire->redirected;r->status=wire->status;
    JS_FreeValue(c,r->url);r->url=JS_NewString(c,wire->url);
    if(JS_IsException(r->url))goto fail;
    r->headers=headers_make(c,JS_UNDEFINED,JS_UNDEFINED,HD_RESPONSE);
    if(JS_IsException(r->headers))goto fail;
    HttpFields *h=JS_GetOpaque(r->headers,headers_class);
    if(headers_ascii(c,h,"content-type",wire->mime))goto fail;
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
static int fetch_drain(JSContext *c,JSRuntime *rt){
    for(unsigned i=0;i<fetch_count;i++){
        FetchTask *task=&fetch_tasks[i];TrialResult *r=&task->result;
        if(transfer(&task->query,sizeof task->query,1)||transfer(r,sizeof *r,0))return -1;
        if(r->abi!=SCRIPT_ABI||r->id!=i+1||r->document_id!=page.document_id||
           r->bytes>TRIAL_RESOURCE||r->data[r->bytes]||r->status>599||r->redirected>1||
           !memchr(r->mime,0,sizeof r->mime)||!memchr(r->url,0,sizeof r->url))return -1;
        if(clock_gettime(CLOCK_MONOTONIC,&start))return -1;
        JSValue result=r->status?fetch_response(c,task):fetch_error(c,"Fetch denied or unavailable");
        if(JS_IsException(result))return -1;
        JSValue output=JS_Call(c,r->status?task->resolve:task->reject,JS_UNDEFINED,1,&result);
        JS_FreeValue(c,result);
        if(JS_IsException(output))return -1;
        JS_FreeValue(c,output);
        if(jobs(c,rt)||interrupt(rt,NULL))return -1;
    }
    /* This private trial closes its initial-only broker before delivery
     * of the first interactive frame. Reject later reads, never issue
     * unframed messages into the UI and control channel. */
    transport_closed=1;
    TrialQuery done={.abi=SCRIPT_ABI,.id=fetch_count+1,.kind=TRIAL_END,.document_id=page.document_id};
    return transfer(&done,sizeof done,1);
}
#endif
