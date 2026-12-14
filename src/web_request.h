#ifndef LILT_WEB_REQUEST_H
#define LILT_WEB_REQUEST_H
/* Request and the Fetch Body mixin. A WebRequest is only a value. Even a
 * well-formed Request grants no I/O rights. Only the host broker decides
 * which resources are addressable from a given page.
 * https://fetch.spec.whatwg.org/#request-class */
enum {RQ_BODY,RQ_CACHE,RQ_CREDENTIALS,RQ_DUPLEX,RQ_HEADERS,RQ_INTEGRITY,RQ_KEEP,
      RQ_METHOD,RQ_MODE,RQ_PRIORITY,RQ_REDIRECT,RQ_REF,RQ_POLICY,RQ_SIGNAL,RQ_WINDOW,RQ_COUNT};
static const char *const request_keys[RQ_COUNT]={
    "body","cache","credentials","duplex","headers","integrity","keepalive",
    "method","mode","priority","redirect","referrer","referrerPolicy","signal","window"};
enum {RQ_URL=RQ_COUNT,RQ_USED,RQ_DEST,RQ_HISTORY,RQ_RELOAD};
typedef struct {
    JSValue entity,method,referrer,integrity,signal;
    const char *cache,*credentials,*mode,*redirect,*policy;
    int keep;
} WebRequest;
static JSClassID request_class;
static void request_free(JSRuntime *rt,JSValue self){
    WebRequest *r=JS_GetOpaque(self,request_class);if(!r)return;
    JS_FreeValueRT(rt,r->entity);JS_FreeValueRT(rt,r->method);
    JS_FreeValueRT(rt,r->referrer);JS_FreeValueRT(rt,r->integrity);
    JS_FreeValueRT(rt,r->signal);js_free_rt(rt,r);
}
static void request_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    WebRequest *r=JS_GetOpaque(self,request_class);if(!r)return;
    JS_MarkValue(rt,r->entity,mark);JS_MarkValue(rt,r->method,mark);
    JS_MarkValue(rt,r->referrer,mark);JS_MarkValue(rt,r->integrity,mark);
    JS_MarkValue(rt,r->signal,mark);
}
static JSValue request_object(JSContext *c,JSValueConst target){
    JSValue proto=JS_IsUndefined(target)?JS_UNDEFINED:JS_GetPropertyStr(c,target,"prototype");
    if(JS_IsException(proto))return proto;
    JSValue obj=JS_IsObject(proto)?JS_NewObjectProtoClass(c,proto,request_class):JS_NewObjectClass(c,request_class);
    JS_FreeValue(c,proto);if(JS_IsException(obj))return obj;
    WebRequest *r=js_mallocz(c,sizeof *r);
    if(!r){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,r);
    r->method=r->referrer=r->integrity=r->signal=r->entity=JS_UNDEFINED;
    return obj;
}
static JSValue request_get(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int key){
    WebRequest *r=JS_GetOpaque2(c,self,request_class);if(!r)return JS_EXCEPTION;
    switch(key){
        case RQ_URL:return response_get(c,r->entity,argc,args,RESP_URL);
        case RQ_BODY:return response_get(c,r->entity,argc,args,RESP_BODY);
        case RQ_USED:return response_get(c,r->entity,argc,args,RESP_USED);
        case RQ_HEADERS:return response_get(c,r->entity,argc,args,RESP_HEADERS);
        case RQ_METHOD:return JS_DupValue(c,r->method);
        case RQ_REF:return JS_DupValue(c,r->referrer);
        case RQ_INTEGRITY:return JS_DupValue(c,r->integrity);
        case RQ_SIGNAL:return JS_DupValue(c,r->signal);
        case RQ_CACHE:return JS_NewString(c,r->cache);
        case RQ_CREDENTIALS:return JS_NewString(c,r->credentials);
        case RQ_DUPLEX:return JS_NewString(c,"half");
        case RQ_MODE:return JS_NewString(c,r->mode);
        case RQ_REDIRECT:return JS_NewString(c,r->redirect);
        case RQ_POLICY:return JS_NewString(c,r->policy);
        case RQ_KEEP:return JS_NewBool(c,r->keep);
        case RQ_DEST:return JS_NewString(c,"");
        default:return JS_FALSE;
    }
}
static JSValue request_method(JSContext *c,JSValueConst val){
    QueryText q={0};
    if(query_text(c,&q,val))return JS_EXCEPTION;
    JSValue result=JS_UNDEFINED;
    if(!q.n||request_bad_method(q.p,q.n))goto bad;
    for(size_t j=0;j<q.n;j++){
        unsigned b=(uint8_t)q.p[j];
        if(!b||(!g_ascii_isalnum(b)&&!strchr("!#$%&'*+-.^_\x60|~",b)))goto bad;
    }
    static const char *const methods[]={"DELETE","GET","HEAD","OPTIONS","POST","PUT",NULL};
    for(unsigned j=0;methods[j];j++)if(!g_ascii_strcasecmp(methods[j],q.p)){
        result=JS_NewString(c,methods[j]);break;
    }
    if(JS_IsUndefined(result))result=query_string(c,q);
    js_free(c,q.p);return result;
bad:
    js_free(c,q.p);return JS_ThrowTypeError(c,"Invalid request method");
}
static const char *request_choice(JSContext *c,JSValueConst v,const char *fallback,const char *const *choices){
    if(JS_IsUndefined(v))return fallback;
    size_t n;const char *s=JS_ToCStringLen(c,&n,v);if(!s)return NULL;
    for(unsigned i=0;choices[i];i++)if(n==strlen(choices[i])&&!memcmp(s,choices[i],n)){
        JS_FreeCString(c,s);return choices[i];
    }
    JS_FreeCString(c,s);JS_ThrowTypeError(c,"Invalid request option");return NULL;
}
static JSValue request_url(JSContext *c,JSValueConst value,int referrer){
    JSValue parts[]={value,JS_NewString(c,page.address)};
    if(JS_IsException(parts[1]))return JS_EXCEPTION;
    JSValue u=url_new(c,url_ctor,2,parts,0);JS_FreeValue(c,parts[1]);
    if(JS_IsException(u))return u;
    WebAddress *a=JS_GetOpaque(u,url_class);
    int external=referrer&&strcmp(a->main,"about:client")&&
        (!a->special||(size_t)(uri_tail(a->main)-a->main)!=strlen(page.origin)||
         memcmp(a->main,page.origin,strlen(page.origin)));
    JSValue href=external?JS_NewString(c,"about:client"):url_property(c,u,0,NULL,URL_HREF);
    JS_FreeValue(c,u);return href;
}
static JSValue request_text(JSContext *c,JSValueConst v){
    QueryText q={0};if(query_text(c,&q,v))return JS_EXCEPTION;
    JSValue result=query_string(c,q);js_free(c,q.p);return result;
}
static int request_options(JSContext *c,WebRequest *r,WebRequest *base,JSValue *x,int nonempty){
    static const char *const modes[]={"cors","same-origin","no-cors",NULL};
    static const char *const caches[]={"default","no-store","reload","no-cache","force-cache","only-if-cached",NULL};
    static const char *const creds[]={"same-origin","omit","include",NULL};
    static const char *const redirects[]={"follow","error","manual",NULL};
    static const char *const priorities[]={"high","low","auto",NULL};
    static const char *const duplex[]={"half",NULL};
    static const char *const policies[]={"","no-referrer","no-referrer-when-downgrade","same-origin",
        "origin","strict-origin","origin-when-cross-origin","strict-origin-when-cross-origin","unsafe-url",NULL};
    r->cache=request_choice(c,x[RQ_CACHE],base?base->cache:"default",caches);if(!r->cache)return -1;
    r->credentials=request_choice(c,x[RQ_CREDENTIALS],base?base->credentials:"same-origin",creds);if(!r->credentials)return -1;
    if(!request_choice(c,x[RQ_DUPLEX],"half",duplex))return -1;
    r->integrity=JS_IsUndefined(x[RQ_INTEGRITY])?(base?JS_DupValue(c,base->integrity):JS_NewString(c,"")):
        request_text(c,x[RQ_INTEGRITY]);
    if(JS_IsException(r->integrity))return -1;
    r->keep=JS_IsUndefined(x[RQ_KEEP])?(base&&base->keep):JS_ToBool(c,x[RQ_KEEP]);
    r->method=JS_IsUndefined(x[RQ_METHOD])?(base?JS_DupValue(c,base->method):JS_NewString(c,"GET")):
        request_method(c,x[RQ_METHOD]);
    if(JS_IsException(r->method))return -1;
    r->mode=request_choice(c,x[RQ_MODE],base?base->mode:"cors",modes);if(!r->mode)return -1;
    if(!request_choice(c,x[RQ_PRIORITY],"auto",priorities))return -1;
    r->redirect=request_choice(c,x[RQ_REDIRECT],base?base->redirect:"follow",redirects);if(!r->redirect)return -1;
    if(JS_IsUndefined(x[RQ_REF])){
        r->referrer=base&&!nonempty?JS_DupValue(c,base->referrer):JS_NewString(c,"about:client");
    }else{
        JSValue str=request_text(c,x[RQ_REF]);if(JS_IsException(str))return -1;
        size_t n;const char *text=JS_ToCStringLen(c,&n,str);
        if(!text){JS_FreeValue(c,str);return -1;}
        JS_FreeCString(c,text);
        if(n){r->referrer=request_url(c,str,1);JS_FreeValue(c,str);}
        else r->referrer=str;
    }
    if(JS_IsException(r->referrer))return -1;
    r->policy=request_choice(c,x[RQ_POLICY],base&&!nonempty?base->policy:"",policies);
    if(!r->policy)return -1;
    if((!strcmp(r->cache,"only-if-cached")&&strcmp(r->mode,"same-origin"))||
       (!JS_IsNull(x[RQ_WINDOW])&&!JS_IsUndefined(x[RQ_WINDOW]))){
        JS_ThrowTypeError(c,"Incompatible request options");return -1;
    }
    return 0;
}
static int request_parts(JSContext *c,WebRequest *r,WebRequest *base,JSValue *x){
    WebResponse *out=JS_GetOpaque(r->entity,response_class);
    WebResponse *from=base?JS_GetOpaque(base->entity,response_class):NULL;
    int simple=!strcmp(r->mode,"no-cors");
    JSValue h=from&&JS_IsUndefined(x[RQ_HEADERS])?from->headers:x[RQ_HEADERS];
    out->headers=headers_make(c,JS_UNDEFINED,h,simple?HD_SIMPLE:HD_REQUEST);
    if(JS_IsException(out->headers))return -1;
    const char *method_name=JS_ToCString(c,r->method);if(!method_name)return -1;
    int no_body=!strcmp(method_name,"GET")||!strcmp(method_name,"HEAD");
    int method_ok=no_body||!simple||!strcmp(method_name,"POST");JS_FreeCString(c,method_name);
    int explicit_body=!JS_IsNull(x[RQ_BODY])&&!JS_IsUndefined(x[RQ_BODY]);
    ByteStream *prior=from?JS_GetOpaque(from->stream,byte_stream_class):NULL;
    if(!method_ok||(no_body&&(explicit_body||prior))){
        JS_ThrowTypeError(c,"Request mode, method and body conflict");return -1;
    }
    if(explicit_body){
        if(JS_GetOpaque(x[RQ_BODY],byte_stream_class)&&(simple||r->keep||JS_IsUndefined(x[RQ_DUPLEX]))){
            JS_ThrowTypeError(c,"Streaming upload requires half duplex and a CORS-capable mode");return -1;
        }
        if(response_extract(c,out,x[RQ_BODY],0))return -1;
    }else if(prior){
        if(prior->locked||prior->disturbed){
            JS_ThrowTypeError(c,"Cannot transfer a used stream");return -1;
        }
        if(!prior->bytes&&(r->keep||simple)){
            JS_ThrowTypeError(c,"Incompatible stream transfer");return -1;
        }
        if(prior->bytes){
            out->stream=byte_stream_make(c,prior->bytes);
            if(JS_IsException(out->stream))return -1;
        }
    }
    r->signal=signal_make(c,base&&JS_IsUndefined(x[RQ_SIGNAL])?base->signal:x[RQ_SIGNAL]);
    if(JS_IsException(r->signal))return -1;
    if(prior&&!explicit_body){
        if(prior->bytes)prior->disturbed=prior->closed=prior->locked=1;
        else{
            if(tee_split(c,from->stream,&out->stream,1,0))return -1;
            prior->disturbed=1;
        }
    }
    return 0;
}
static JSValue request_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int op){
    (void)op;
    if(!argc)return JS_ThrowTypeError(c,"Request requires an input");
    JSValue obj=request_object(c,target);if(JS_IsException(obj))return obj;
    WebRequest *r=JS_GetOpaque(obj,request_class),*base=JS_GetOpaque(argv[0],request_class);
    JSValue x[RQ_COUNT];int any=0,error=0;
    for(int i=0;i<RQ_COUNT;i++)x[i]=JS_UNDEFINED;
    for(int i=0;i<RQ_COUNT;i++){
        x[i]=optional_property(c,argc>1?argv[1]:JS_UNDEFINED,request_keys[i]);
        if(JS_IsException(x[i])){error=1;break;}
        if(!JS_IsUndefined(x[i]))any=1;
    }
    if(!error){
        r->entity=response_object(c,JS_UNDEFINED);
        if(JS_IsException(r->entity))error=1;
        else{
            WebResponse *out=JS_GetOpaque(r->entity,response_class);
            JS_FreeValue(c,out->url);
            WebResponse *original=base?JS_GetOpaque(base->entity,response_class):NULL;
            out->url=original?JS_DupValue(c,original->url):request_url(c,argv[0],0);
            error=JS_IsException(out->url)||request_options(c,r,base,x,any)||request_parts(c,r,base,x);
        }
    }
    for(int i=0;i<RQ_COUNT;i++)JS_FreeValue(c,x[i]);
    if(error){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    return obj;
}
static JSValue request_call(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int key){
    WebRequest *r=JS_GetOpaque2(c,self,request_class);
    if(!r)return key<0?JS_EXCEPTION:settled(c,JS_EXCEPTION);
    JSValue entity=response_call(c,r->entity,argc,args,key);
    if(key>=0||JS_IsException(entity))return entity;
    JSValue obj=request_object(c,JS_UNDEFINED);
    if(JS_IsException(obj)){JS_FreeValue(c,entity);return obj;}
    WebRequest *copy=JS_GetOpaque(obj,request_class);
    *copy=*r;copy->entity=entity;copy->method=JS_DupValue(c,r->method);
    copy->referrer=JS_DupValue(c,r->referrer);copy->integrity=JS_DupValue(c,r->integrity);
    copy->signal=signal_make(c,r->signal);
    if(JS_IsException(copy->signal)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    return obj;
}
static int location_begin(JSContext *c,JSValueConst global,JSValueConst doc){
    JSValue value=JS_NewString(c,page.address);
    if(JS_IsException(value))return -1;
    JSValue url=url_new(c,url_ctor,1,&value,0);JS_FreeValue(c,value);
    if(JS_IsException(url))return -1;
    /* Snapshot only: no location setter or implicit navigation. */
    JSValue location=JS_NewObject(c);if(JS_IsException(location)){JS_FreeValue(c,url);return -1;}
    const char *const names[]={"href","protocol","host","hostname","port","pathname","search","hash","origin"};
    const int modes[]={URL_HREF,URL_PROTOCOL,URL_HOST,URL_HOSTNAME,URL_PORT,URL_PATH,URL_SEARCH,URL_HASH,URL_ORIGIN};
    int rc=0;
    for(unsigned i=0;i<G_N_ELEMENTS(names)&&!rc;i++){
        JSValue field=url_property(c,url,0,NULL,modes[i]);
        rc=JS_IsException(field)||JS_DefinePropertyValueStr(c,location,names[i],field,JS_PROP_ENUMERABLE)<0;
    }
    JS_FreeValue(c,url);
    if(!rc)rc=JS_DefinePropertyValueStr(c,global,"location",JS_DupValue(c,location),JS_PROP_ENUMERABLE)<0||
        JS_DefinePropertyValueStr(c,doc,"location",JS_DupValue(c,location),JS_PROP_ENUMERABLE)<0||
        JS_DefinePropertyValueStr(c,doc,"URL",JS_NewString(c,page.address),JS_PROP_ENUMERABLE)<0;
    JS_FreeValue(c,location);return rc?-1:0;
}
static int requests_begin(JSContext *c,JSValueConst global,JSValueConst doc){
    const JSClassDef cls={.class_name="Request",.finalizer=request_free,.gc_mark=request_mark};
    JS_NewClassID(&request_class);
    if(JS_NewClass(JS_GetRuntime(c),request_class,&cls))return -1;
    JSValue p=JS_NewObject(c);JS_SetClassProto(c,request_class,JS_DupValue(c,p));
    JSValue ctor=JS_NewCFunctionMagic(c,request_new,"Request",1,JS_CFUNC_constructor_magic,0);
    if(JS_SetConstructor(c,ctor,p)<0){JS_FreeValue(c,ctor);JS_FreeValue(c,p);return -1;}
    web_label(c,global,p,"Request");
    for(int i=0;i<RQ_COUNT;i++)if(i!=RQ_PRIORITY&&i!=RQ_WINDOW)
        media_getset(c,p,request_keys[i],request_get,i,0);
    const char *more[]={"url","bodyUsed","destination","isHistoryNavigation","isReloadNavigation"};
    for(unsigned i=0;i<G_N_ELEMENTS(more);i++)media_getset(c,p,more[i],request_get,RQ_URL+(int)i,0);
    const char *readers[]={"text","arrayBuffer","bytes","json","blob","formData"};
    for(unsigned i=0;i<G_N_ELEMENTS(readers);i++)method(c,p,readers[i],request_call,0,i);
    method(c,p,"clone",request_call,0,-1);
    JS_FreeValue(c,p);if(JS_SetPropertyStr(c,global,"Request",ctor)<0)return -1;
    return location_begin(c,global,doc);
}
#endif
