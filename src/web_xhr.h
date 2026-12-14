#ifndef LILT_WEB_XHR_H
#define LILT_WEB_XHR_H
/* Realm-owned async XMLHttpRequest state machine. Creating/opening an XHR
 * grants no authority. The production and offline observation interpreters
 * never receive a network handle; even the private fixture uses only the
 * existing document-scoped, policy-checked broker. */
enum { XH_LIMIT=32, XH_DEFAULT=0, XH_TEXT, XH_ARRAY, XH_JSON, XH_BLOB };
typedef struct {
    JSValue object,upload,address,headers,response,reply_url;
    unsigned epoch,state,status,sending,timeout,credentials,method_get,format;
    int64_t sent_ms;
    char mime[256];
    uint32_t loaded;
} Xhr;
static JSValue xhr_proto[3];
static Xhr xhr_pool[XH_LIMIT];
static unsigned xhr_count;
static const char *const xhr_kinds[]={"","text","arraybuffer","json","blob"};
static int64_t xhr_ms(void){
    struct timespec t={0};clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
static Xhr *xhr_get(JSContext *c,JSValueConst self){
    for(unsigned i=0;i<xhr_count;i++)if(identical(xhr_pool[i].object,self))return &xhr_pool[i];
    JS_ThrowTypeError(c,"Expected XMLHttpRequest");return NULL;
}
static void xhr_clear(JSContext *c,Xhr *x){
    JS_FreeValue(c,x->response);x->response=JS_NULL;
    JS_FreeValue(c,x->reply_url);x->reply_url=JS_UNDEFINED;
    x->status=x->loaded=0;x->mime[0]=0;
}
static JSValue xhr_illegal(JSContext *c,const char *why){return throw_dom(c,"InvalidStateError",why);}
static int xhr_emit(JSContext *c,Xhr *x,const char *name){
    JSValue e=new_event(c,name,0,0,0,0);
    if(JS_IsException(e))return -1;
    event_state(e)->trusted=1;
    if(strcmp(name,"readystatechange")){
        JS_DefinePropertyValueStr(c,e,"loaded",JS_NewUint32(c,x->loaded),JS_PROP_ENUMERABLE);
        JS_DefinePropertyValueStr(c,e,"total",JS_NewInt32(c,0),JS_PROP_ENUMERABLE);
        JS_DefinePropertyValueStr(c,e,"lengthComputable",JS_FALSE,JS_PROP_ENUMERABLE);
    }
    JSValue value=dispatch(c,x->object,e);
    int failed=JS_IsException(value);
    JS_FreeValue(c,value);JS_FreeValue(c,e);return failed?-1:0;
}
static int xhr_state(JSContext *c,Xhr *x,unsigned state){
    x->state=state;return xhr_emit(c,x,"readystatechange");
}
static int xhr_current(const Xhr *x,unsigned epoch){return x->epoch==epoch&&x->sending;}
static int xhr_finish(JSContext *c,Xhr *x,const char *kind){
    unsigned token=x->epoch;
    x->sending=0;
    if(strcmp(kind,"load"))xhr_clear(c,x);
    if(xhr_state(c,x,4))return -1;
    if(x->epoch==token&&xhr_emit(c,x,kind))return -1;
    return x->epoch==token?xhr_emit(c,x,"loadend"):0;
}
static JSValue xhr_offline(JSContext *c,int argc,JSValueConst *argv){
    uint32_t slot=0,epoch=0;
    if(argc!=2||JS_ToUint32(c,&slot,argv[0])||JS_ToUint32(c,&epoch,argv[1])||slot>=xhr_count)
        return JS_ThrowTypeError(c,"Invalid request record");
    Xhr *x=xhr_pool+slot;
    return xhr_current(x,epoch)&&xhr_finish(c,x,"error")?JS_EXCEPTION:JS_UNDEFINED;
}
#ifdef LILT_TEST_NETWORK
static int xhr_enqueue(JSContext *c,Xhr *x);
static int xhr_deliver(JSContext *c,Xhr *x,unsigned epoch,unsigned status,const char *url,
                       const char *mime,const uint8_t *bytes,size_t size){
    if(!xhr_current(x,epoch))return 0;
    if(x->timeout&&xhr_ms()-x->sent_ms>=x->timeout)return xhr_finish(c,x,"timeout");
    if(!status||strlen(mime)>=sizeof x->mime)return xhr_finish(c,x,"error");
    x->status=status;strcpy(x->mime,mime);x->reply_url=JS_NewString(c,url);
    if(JS_IsException(x->reply_url)||xhr_state(c,x,2))return -1;
    if(!xhr_current(x,epoch))return 0;
    Payload *payload=NULL;
    if(payload_append(c,&payload,bytes,size))return -1;
    JSValue result=x->format==XH_BLOB?blob_object(c,JS_UNDEFINED,payload,mime):
        payload_read(c,payload,x->format==XH_JSON?READ_JSON:x->format==XH_ARRAY?READ_ARRAYBUFFER:READ_TEXT);
    payload_drop(JS_GetRuntime(c),payload);
    if(JS_IsException(result)){
        if(x->format!=XH_JSON)return -1;
        JS_FreeValue(c,JS_GetException(c));result=JS_NULL;
    }
    x->response=result;x->loaded=(uint32_t)size;
    if(size){
        if(xhr_state(c,x,3))return -1;
        if(!xhr_current(x,epoch))return 0;
        if(xhr_emit(c,x,"progress"))return -1;
        if(!xhr_current(x,epoch))return 0;
    }
    return xhr_finish(c,x,"load");
}
#endif
static JSValue xhr_new(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    if(mode)return JS_ThrowTypeError(c,"Illegal constructor");
    if(xhr_count>=XH_LIMIT)return JS_ThrowRangeError(c,"Too many requests");
    JSValue proto=JS_GetPropertyStr(c,self,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue o=JS_NewObjectProto(c,JS_IsObject(proto)?proto:xhr_proto[0]);
    JS_FreeValue(c,proto);if(JS_IsException(o))return o;
    JSValue upload=JS_NewObjectProto(c,xhr_proto[2]);
    if(JS_IsException(upload)){JS_FreeValue(c,o);return JS_EXCEPTION;}
    Xhr *x=&xhr_pool[xhr_count++];
    x->object=JS_DupValue(c,o);x->upload=upload;
    x->address=x->headers=x->reply_url=JS_UNDEFINED;x->response=JS_NULL;x->format=XH_DEFAULT;
    return o;
}
static JSValue xhr_open(JSContext *c,Xhr *x,int argc,JSValueConst *argv){
    if(argc<2)return JS_ThrowTypeError(c,"open requires method and URL");
    size_t length;const char *method=JS_ToCStringLen(c,&length,argv[0]);if(!method)return JS_EXCEPTION;
    int bad=!length||length>512,forbidden=request_bad_method(method,length);
    for(size_t i=0;i<length&&!bad;i++){
        unsigned char v=method[i];
        if(!v||(!g_ascii_isalnum(v)&&!strchr("!#$%&'*+-.^_\x60|~",v)))bad=1;
    }
    int get=!g_ascii_strcasecmp(method,"GET");JS_FreeCString(c,method);
    if(bad)return throw_dom(c,"SyntaxError","Invalid method");
    if(forbidden)return throw_dom(c,"SecurityError","Forbidden method");
    if(argc>2&&!JS_IsUndefined(argv[2])&&!JS_ToBool(c,argv[2]))
        return throw_dom(c,"InvalidAccessError","Synchronous requests are unavailable");
    for(int i=3;i<argc&&i<5;i++)if(!JS_IsNull(argv[i])&&!JS_IsUndefined(argv[i]))
        return throw_dom(c,"SecurityError","URL credentials are not supported");
    JSValue url=request_url(c,argv[1],0);
    if(JS_IsException(url)){
        JS_FreeValue(c,JS_GetException(c));return throw_dom(c,"SyntaxError","Invalid request URL");
    }
    JSValue headers=headers_make(c,JS_UNDEFINED,JS_UNDEFINED,HD_REQUEST);
    if(JS_IsException(headers)){JS_FreeValue(c,url);return JS_EXCEPTION;}
    JS_FreeValue(c,x->address);JS_FreeValue(c,x->headers);
    x->address=url;x->headers=headers;x->method_get=get;
    x->epoch++;x->sending=0;xhr_clear(c,x);
    return x->state!=1&&xhr_state(c,x,1)?JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue xhr_send(JSContext *c,Xhr *x){
    if(x->state!=1||x->sending)return xhr_illegal(c,"Request is not ready");
    x->sending=1;x->sent_ms=xhr_ms();
    unsigned token=++x->epoch;
    if(xhr_emit(c,x,"loadstart"))return JS_EXCEPTION;
    if(!xhr_current(x,token))return JS_UNDEFINED;
#ifdef LILT_TEST_NETWORK
    int queued=xhr_enqueue(c,x);
    if(queued)return queued<0?JS_EXCEPTION:JS_UNDEFINED;
#endif
    /* Schedule denial rather than claiming that an HTTP transaction ran. */
    JSValue a[]={JS_NewUint32(c,(uint32_t)(x-xhr_pool)),JS_NewUint32(c,token)};
    int ret=JS_EnqueueJob(c,xhr_offline,2,a);
    JS_FreeValue(c,a[0]);JS_FreeValue(c,a[1]);return ret<0?JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue xhr_abort(JSContext *c,Xhr *x){
    unsigned token=x->epoch;
    if(x->sending&&xhr_finish(c,x,"abort"))return JS_EXCEPTION;
    if(x->epoch==token&&x->state==4){x->epoch++;x->state=0;xhr_clear(c,x);}
    return JS_UNDEFINED;
}
static JSValue xhr_method(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    Xhr *x=xhr_get(c,self);if(!x)return JS_EXCEPTION;
    if(op==0)return xhr_open(c,x,argc,argv);
    if(op==1)return xhr_send(c,x);
    if(op==2)return xhr_abort(c,x);
    if(op==3){
        if(x->state!=1||x->sending)return xhr_illegal(c,"Headers are frozen");
        if(argc<2)return JS_ThrowTypeError(c,"Missing header name or value");
        JSValue h=JS_DupValue(c,x->headers);
        JSValue out=headers_call(c,h,argc,argv,HD_APPEND);
        JS_FreeValue(c,h);
        if(!JS_IsException(out))return out;
        JS_FreeValue(c,JS_GetException(c));
        return throw_dom(c,"SyntaxError","Invalid request header");
    }
    if(op==4){
        if(!argc)return JS_ThrowTypeError(c,"Missing header");
        size_t n;const char *s=JS_ToCStringLen(c,&n,argv[0]);if(!s)return JS_EXCEPTION;
        int found=n==12&&!g_ascii_strcasecmp(s,"content-type")&&x->state>=2&&*x->mime;
        JS_FreeCString(c,s);return found?JS_NewString(c,x->mime):JS_NULL;
    }
    if(op==5){
        if(x->state<2||!*x->mime)return JS_NewString(c,"");
        char headers[288];snprintf(headers,sizeof headers,"content-type: %s\r\n",x->mime);
        return JS_NewString(c,headers);
    }
    return JS_ThrowTypeError(c,"Unknown request operation");
}
static JSValue xhr_property(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int field){
    Xhr *x=xhr_get(c,self);if(!x)return JS_EXCEPTION;
    if(field>=16){
        if(!argc)return JS_ThrowTypeError(c,"Missing property value");
        if(field==16)return JS_ToUint32(c,&x->timeout,argv[0])<0?JS_EXCEPTION:JS_UNDEFINED;
        if(field==17){
            if(x->state>1||x->sending)return xhr_illegal(c,"Credentials already fixed");
            x->credentials=!!JS_ToBool(c,argv[0]);return JS_UNDEFINED;
        }
        size_t n;const char *s=JS_ToCStringLen(c,&n,argv[0]);if(!s)return JS_EXCEPTION;
        int mode=-1;
        for(unsigned i=0;i<G_N_ELEMENTS(xhr_kinds);i++)
            if(n==strlen(xhr_kinds[i])&&!memcmp(s,xhr_kinds[i],n))mode=(int)i;
        JS_FreeCString(c,s);
        if(mode<0)return JS_UNDEFINED;
        if(x->state>=3)return xhr_illegal(c,"Response type already fixed");
        x->format=(unsigned)mode;return JS_UNDEFINED;
    }
    switch(field){
    case 0:return JS_NewUint32(c,x->timeout);
    case 1:return JS_NewBool(c,x->credentials);
    case 2:return JS_NewString(c,xhr_kinds[x->format]);
    case 3:return JS_NewUint32(c,x->state);
    case 4:return JS_NewUint32(c,x->status);
    case 5:return JS_NewString(c,""); /* Transport does not expose a reason phrase. */
    case 6:return JS_IsUndefined(x->reply_url)?JS_NewString(c,""):JS_DupValue(c,x->reply_url);
    case 7:
        if(x->format>XH_TEXT)return x->state==4?JS_DupValue(c,x->response):JS_NULL;
        break;
    case 8:if(x->format>XH_TEXT)return xhr_illegal(c,"Expected text response");break;
    case 9:return JS_DupValue(c,x->upload);
    default:return JS_NULL;
    }
    return x->state>=3&&JS_IsString(x->response)?JS_DupValue(c,x->response):JS_NewString(c,"");
}
static int xhr_begin(JSContext *c,JSValue global){
    const char *interfaces[]={"XMLHttpRequest","XMLHttpRequestEventTarget","XMLHttpRequestUpload"};
    const char *methods[]={"open","send","abort","setRequestHeader","getResponseHeader","getAllResponseHeaders"};
    const int arity[]={2,0,0,2,1,0};
    const char *props[]={"timeout","withCredentials","responseType","readyState","status","statusText",
                        "responseURL","response","responseText","upload","responseXML"};
    const char *states[]={"UNSENT","OPENED","HEADERS_RECEIVED","LOADING","DONE"};
    const char *handlers[]={"onloadstart","onprogress","onabort","onerror","onload","ontimeout","onloadend"};
    for(int i=0;i<3;i++){
        int which=i==0?1:i==1?2:0;
        JSValue p=xhr_proto[which]=JS_NewObjectProto(c,i?xhr_proto[1]:proto_target);
        if(JS_IsException(p))return -1;
        const char *name=interfaces[which];web_label(c,global,p,name);
        JSValue fn=JS_NewCFunctionMagic(c,xhr_new,name,0,JS_CFUNC_constructor_magic,which);
        if(JS_IsException(fn)||JS_SetConstructor(c,fn,p)<0){JS_FreeValue(c,fn);return -1;}
        if(which==1)for(unsigned j=0;j<G_N_ELEMENTS(handlers);j++)JS_SetPropertyStr(c,p,handlers[j],JS_NULL);
        if(!which){
            for(unsigned j=0;j<G_N_ELEMENTS(states);j++){
                JS_DefinePropertyValueStr(c,p,states[j],JS_NewUint32(c,j),JS_PROP_ENUMERABLE);
                JS_DefinePropertyValueStr(c,fn,states[j],JS_NewUint32(c,j),JS_PROP_ENUMERABLE);
            }
            JS_SetPropertyStr(c,p,"onreadystatechange",JS_NULL);
            for(unsigned j=0;j<G_N_ELEMENTS(methods);j++)method(c,p,methods[j],xhr_method,arity[j],(int)j);
            for(unsigned j=0;j<G_N_ELEMENTS(props);j++){
                JSAtom key=JS_NewAtom(c,props[j]);
                JSValue get=JS_NewCFunctionMagic(c,xhr_property,props[j],0,JS_CFUNC_generic_magic,(int)j);
                JSValue set=j<3?JS_NewCFunctionMagic(c,xhr_property,props[j],1,JS_CFUNC_generic_magic,(int)j+16):JS_UNDEFINED;
                int result=JS_DefinePropertyGetSet(c,p,key,get,set,JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
                JS_FreeAtom(c,key);if(result<0){JS_FreeValue(c,fn);return -1;}
            }
        }
        if(JS_SetPropertyStr(c,global,name,fn)<0)return -1;
    }
    return 0;
}
static void xhr_end(JSContext *c){
    for(unsigned i=0;i<xhr_count;i++){
        Xhr *x=xhr_pool+i;xhr_clear(c,x);
        JS_FreeValue(c,x->object);JS_FreeValue(c,x->upload);
        JS_FreeValue(c,x->address);JS_FreeValue(c,x->headers);
    }
    for(unsigned i=0;i<3;i++)JS_FreeValue(c,xhr_proto[i]);
}
#endif
