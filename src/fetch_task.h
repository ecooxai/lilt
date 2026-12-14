#ifndef LILT_FETCH_TASK_H
#define LILT_FETCH_TASK_H
#include "fetch_wire.h"
#include <strings.h>
/* The worker never opens a socket. Only a separately compiled, synthetic-
 * origin test uses this transport. No filesystem or privileged operations. */
typedef struct {
    JSValue resolve,reject,response,headers;
    int consumed;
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
        JS_FreeValue(c,f->response);JS_FreeValue(c,f->headers);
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
static JSValue fetch_body(JSContext *c,JSValueConst obj,int argc,JSValueConst *argv,int key){
    for(unsigned i=0;i<fetch_count;i++){
        FetchTask *t=&fetch_tasks[i];
        if(key==2&&identical(t->headers,obj)){
            if(argc<1)return JS_ThrowTypeError(c,"Expected a header name");
            const char *name=JS_ToCString(c,argv[0]);if(!name)return JS_EXCEPTION;
            int known=!strcasecmp(name,"content-type");JS_FreeCString(c,name);
            return known?JS_NewString(c,t->result.mime):JS_NULL;
        }
        if(!identical(t->response,obj))continue;
        if(key==3)return JS_NewBool(c,t->consumed);
        if(t->consumed)return media_promise(c,fetch_error(c,"Body already read"),1);
        t->consumed=1;
        if(key==4){
            JSValue data=JS_NewArrayBufferCopy(c,(const uint8_t*)t->result.data,t->result.bytes);
            return JS_IsException(data)?JS_EXCEPTION:media_promise(c,data,0);
        }
        if(strcasecmp(t->result.mime,"text/plain")&&strcasecmp(t->result.mime,"application/json"))
            return media_promise(c,fetch_error(c,"Expected an array buffer"),1);
        JSValue value=key?JS_ParseJSON(c,t->result.data,t->result.bytes,"response.json"):
            JS_NewStringLen(c,t->result.data,t->result.bytes);
        return JS_IsException(value)?media_promise(c,JS_GetException(c),1):media_promise(c,value,0);
    }
    return JS_ThrowTypeError(c,"Expected a response");
}
static JSValue fetch_response(JSContext *c,FetchTask *task){
    TrialResult *r=&task->result;
    JSValue body=task->response=JS_NewObject(c);
    JSValue headers=task->headers=JS_NewObject(c);
    if(JS_IsException(body)||JS_IsException(headers))return JS_EXCEPTION;
    JS_DefinePropertyValueStr(c,body,"status",JS_NewInt32(c,(int)r->status),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,body,"url",JS_NewString(c,r->url),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,body,"ok",JS_NewBool(c,r->status>=200&&r->status<300),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,body,"redirected",JS_NewBool(c,r->redirected),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,body,"type",JS_NewString(c,"basic"),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,body,"headers",JS_DupValue(c,headers),JS_PROP_ENUMERABLE);
    media_getset(c,body,"bodyUsed",fetch_body,3,0);
    method(c,headers,"get",fetch_body,1,2);
    method(c,body,"text",fetch_body,0,0);method(c,body,"json",fetch_body,0,1);
    method(c,body,"arrayBuffer",fetch_body,0,4);
    return JS_DupValue(c,body);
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
