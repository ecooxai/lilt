#ifndef LILT_WEB_RESPONSE_H
#define LILT_WEB_RESPONSE_H
#include <sys/random.h>
/* Fetch's in-memory Response API. No URL here opens a connection or file.
 * The separate fixture transport may also populate this same representation. */
static JSClassID response_class;
enum {RESP_NEW,RESP_JSON,RESP_ERROR,RESP_REDIRECT};
enum {RESP_TYPE,RESP_URL,RESP_REDIRECTED,RESP_STATUS,RESP_OK,RESP_TEXT,RESP_HEADERS,RESP_BODY,RESP_USED};
typedef struct {
    JSValue stream,headers,url,phrase;
    const char *kind;
    int status,redirected;
} WebResponse;
static void response_free(JSRuntime *rt,JSValue self){
    WebResponse *r=JS_GetOpaque(self,response_class);if(!r)return;
    JS_FreeValueRT(rt,r->stream);JS_FreeValueRT(rt,r->headers);
    JS_FreeValueRT(rt,r->url);JS_FreeValueRT(rt,r->phrase);js_free_rt(rt,r);
}
static void response_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    WebResponse *r=JS_GetOpaque(self,response_class);if(!r)return;
    JS_MarkValue(rt,r->stream,mark);JS_MarkValue(rt,r->headers,mark);
    JS_MarkValue(rt,r->url,mark);JS_MarkValue(rt,r->phrase,mark);
}
static JSValue response_object(JSContext *c,JSValueConst target){
    JSValue proto=JS_IsUndefined(target)?JS_UNDEFINED:JS_GetPropertyStr(c,target,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue obj=JS_IsUndefined(proto)?JS_NewObjectClass(c,response_class):JS_NewObjectProtoClass(c,proto,response_class);
    JS_FreeValue(c,proto);if(JS_IsException(obj))return obj;
    WebResponse *r=js_mallocz(c,sizeof *r);
    if(!r){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,r);
    r->stream=JS_NULL;r->headers=JS_UNDEFINED;r->kind="default";r->status=200;
    r->url=JS_NewString(c,"");r->phrase=JS_NewString(c,"");
    if(JS_IsException(r->url)||JS_IsException(r->phrase)){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    return obj;
}
static JSValue response_get(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;
    WebResponse *r=JS_GetOpaque2(c,self,response_class);if(!r)return JS_EXCEPTION;
    switch(key){
        case RESP_TYPE:return JS_NewString(c,r->kind);
        case RESP_URL:return JS_DupValue(c,r->url);
        case RESP_REDIRECTED:return JS_NewBool(c,r->redirected);
        case RESP_STATUS:return JS_NewInt32(c,r->status);
        case RESP_OK:return JS_NewBool(c,r->status>=200&&r->status<=299);
        case RESP_TEXT:return JS_DupValue(c,r->phrase);
        case RESP_HEADERS:return JS_DupValue(c,r->headers);
        case RESP_BODY:return JS_DupValue(c,r->stream);
        default:{
            ByteStream *s=JS_GetOpaque(r->stream,byte_stream_class);
            return JS_NewBool(c,s&&s->disturbed);
        }
    }
}
static int response_init(JSContext *c,WebResponse *r,JSValueConst init){
    JSValue h=optional_property(c,init,"headers");if(JS_IsException(h))return -1;
    r->headers=headers_make(c,JS_UNDEFINED,h,HD_RESPONSE);JS_FreeValue(c,h);
    if(JS_IsException(r->headers))return -1;
    JSValue status=optional_property(c,init,"status");if(JS_IsException(status))return -1;
    uint32_t code=200;
    int bad=!JS_IsUndefined(status)&&JS_ToUint32(c,&code,status)<0;JS_FreeValue(c,status);
    if(bad)return -1;
    r->status=code&65535;
    if(r->status<200||r->status>599){JS_ThrowRangeError(c,"Expected HTTP status 200–599");return -1;}
    JSValue phrase=optional_property(c,init,"statusText");
    if(JS_IsException(phrase))return -1;
    if(!JS_IsUndefined(phrase)){
        QueryText text={0};bad=query_text(c,&text,phrase);
        if(!bad&&!http_byte_string(&text,1)){JS_ThrowTypeError(c,"Invalid status text");bad=1;}
        if(!bad){
            JS_FreeValue(c,r->phrase);r->phrase=query_string(c,text);bad=JS_IsException(r->phrase);
        }
        js_free(c,text.p);
    }
    JS_FreeValue(c,phrase);return bad?-1:0;
}
static int append_string(JSContext *c,Payload **slot,const char *str){
    return payload_append(c,slot,str,strlen(str));
}
static int form_text(JSContext *c,Payload **slot,QueryText part,int name){
    for(size_t i=0;i<part.n;){
        size_t start=i;
        while(i<part.n&&part.p[i]!='\r'&&part.p[i]!='\n'&&(!name||part.p[i]!='"'))i++;
        if(i>start&&payload_append(c,slot,part.p+start,i-start))return -1;
        if(i==part.n)break;
        if(part.p[i]=='"'){if(append_string(c,slot,"%22"))return -1;i++;continue;}
        if(part.p[i]=='\r'&&i+1<part.n&&part.p[i+1]=='\n')i++;
        i++;
        if(append_string(c,slot,name?"%0D%0A":"\r\n"))return -1;
    }
    return 0;
}
static int encode_form(JSContext *c,Query *q,Payload **slot,char mime[100]){
    char token[35]="--";uint8_t rnd[16];
    if(getrandom(rnd,sizeof rnd,0)!=(ssize_t)sizeof rnd){JS_ThrowInternalError(c,"No boundary entropy");return -1;}
    for(unsigned i=0;i<sizeof rnd;i++)snprintf(token+2+i*2,3,"%02x",rnd[i]);
    snprintf(mime,100,"multipart/form-data; boundary=%s",token+2);
    for(unsigned i=0;i<q->count;i++){
        if(append_string(c,slot,token)||append_string(c,slot,"\r\nContent-Disposition: form-data; name=\"")||
           form_text(c,slot,q->items[i].key,1)||append_string(c,slot,"\"\r\n\r\n")||
           form_text(c,slot,q->items[i].value,0)||append_string(c,slot,"\r\n"))return -1;
    }
    return append_string(c,slot,token)||append_string(c,slot,"--\r\n");
}
static int response_extract(JSContext *c,WebResponse *r,JSValueConst source,int json){
    if(!json&&(JS_IsUndefined(source)||JS_IsNull(source)))return 0;
    if(r->status==204||r->status==205||r->status==304){
        JS_ThrowTypeError(c,"A null-body status does not permit a payload");return -1;
    }
    ByteStream *existing=JS_GetOpaque(source,byte_stream_class);
    if(existing&&!json){
        if(existing->disturbed||existing->locked){JS_ThrowTypeError(c,"Stream already in use");return -1;}
        r->stream=JS_DupValue(c,source);return 0;
    }
    const char *mime=NULL;char form_mime[100];Payload *buf=NULL;int rc=0;
    Query *q=JS_GetOpaque(source,params_class);
    if(json){
        JSValue serialized=JS_JSONStringify(c,source,JS_UNDEFINED,JS_UNDEFINED);
        if(JS_IsException(serialized))return -1;
        if(JS_IsUndefined(serialized)){JS_ThrowTypeError(c,"Not serializable as JSON");return -1;}
        rc=payload_value(c,&buf,serialized,NULL);JS_FreeValue(c,serialized);
        mime="application/json";
    }else if(q&&q->form){
        rc=encode_form(c,q,&buf,form_mime);mime=form_mime;
    }else if(q){
        JSValue str=query_format(c,q);
        if(JS_IsException(str))return -1;
        rc=payload_value(c,&buf,str,NULL);JS_FreeValue(c,str);
        mime="application/x-www-form-urlencoded;charset=UTF-8";
    }else rc=payload_value(c,&buf,source,&mime);
    if(!rc&&mime){
        HttpFields *h=JS_GetOpaque(r->headers,headers_class);
        if(!headers_find(h,"content-type"))rc=headers_ascii(c,h,"content-type",mime);
    }
    if(!rc){r->stream=byte_stream_make(c,buf);rc=JS_IsException(r->stream);}
    payload_drop(JS_GetRuntime(c),buf);return rc?-1:0;
}
static int response_redirect(JSContext *c,WebResponse *r,int argc,JSValueConst *argv){
    uint32_t code=302;
    if(argc>1&&!JS_IsUndefined(argv[1])&&JS_ToUint32(c,&code,argv[1])<0)return -1;
    code&=65535;
    if(code!=301&&code!=302&&code!=303&&code!=307&&code!=308){
        JS_ThrowRangeError(c,"Expected a redirect status");return -1;
    }
    JSValue addr=JS_CallConstructor(c,url_ctor,1,argv);
    if(JS_IsException(addr))return -1;
    JSValue value=url_property(c,addr,0,NULL,URL_HREF);JS_FreeValue(c,addr);
    if(JS_IsException(value))return -1;
    const char *s=JS_ToCString(c,value);JS_FreeValue(c,value);
    if(!s)return -1;
    r->status=(int)code;
    HttpFields *h=JS_GetOpaque(r->headers,headers_class);
    int rc=headers_ascii(c,h,"location",s);JS_FreeCString(c,s);return rc;
}
static JSValue response_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int op){
    if((op==RESP_JSON||op==RESP_REDIRECT)&&!argc)return JS_ThrowTypeError(c,"Expected a value");
    JSValue out=response_object(c,op==RESP_NEW?target:JS_UNDEFINED);
    if(JS_IsException(out))return out;
    WebResponse *r=JS_GetOpaque(out,response_class);
    JSValueConst init=argc>1&&op<=RESP_JSON?argv[1]:JS_UNDEFINED;
    int rc=response_init(c,r,init);
    if(!rc&&op<=RESP_JSON)rc=response_extract(c,r,argc?argv[0]:JS_UNDEFINED,op==RESP_JSON);
    if(!rc&&op>=RESP_ERROR){
        if(op==RESP_ERROR){r->status=0;r->kind="error";}
        else rc=response_redirect(c,r,argc,argv);
        HttpFields *h=JS_GetOpaque(r->headers,headers_class);h->guard=HD_IMMUTABLE;
    }
    if(rc){JS_FreeValue(c,out);return JS_EXCEPTION;}
    return out;
}
/* Multipart text fields only. Missing delimiters, files and incomplete
 * bodies are rejected, not silently treated as empty fields. */
static int form_parse(JSContext *c,Query *q,const char *mime,const Payload *body){
    const char *text=body?(const char *)body->data:"";
    size_t n=body?body->len:0;
    if(!mime)goto invalid;
    size_t m=strcspn(mime,";");while(m&&g_ascii_isspace(mime[m-1]))m--;
    const char *urlencoded="application/x-www-form-urlencoded";
    if(m==strlen(urlencoded)&&!g_ascii_strncasecmp(mime,urlencoded,m)){
        QueryText raw={(char *)text,n};
        return query_parse_raw(c,q,raw,0);
    }
    if(m!=strlen("multipart/form-data")||g_ascii_strncasecmp(mime,"multipart/form-data",m))goto invalid;
    const char *token=strcasestr(mime,"boundary=");
    if(!token)goto invalid;
    token+=9;int quoted=*token=='"';if(quoted)token++;
    size_t len=strcspn(token,quoted?"\"":"; \t");
    if(!len||len>70||(quoted&&token[len]!='"'))goto invalid;
    char mark[75]="\r\n--";memcpy(mark+4,token,len);size_t span=len+4;
    const char *p=text,*end=text+n;
    if(n<span-2||memcmp(p,mark+2,span-2))goto invalid;
    p+=span-2;
    while(end-p>=2){
        if(!memcmp(p,"--",2))return 0;
        const char *prefix="\r\nContent-Disposition: form-data; name=\"";
        size_t z=strlen(prefix);
        if((size_t)(end-p)<z||g_ascii_strncasecmp(p,prefix,z))goto invalid;
        p+=z;
        const char *stop=memmem(p,(size_t)(end-p),"\"\r\n\r\n",5);
        if(!stop||memchr(p,'\r',stop-p)||memchr(p,'\n',stop-p))goto invalid;
        const char *value=stop+5,*next=memmem(value,(size_t)(end-value),mark,span);
        if(!next)goto invalid;
        QueryPair field={0};
        if(query_utf8(c,&field.key,p,(size_t)(stop-p),0)||
           query_utf8(c,&field.value,value,(size_t)(next-value),0)||query_add(c,q,&field)){
            query_dispose(JS_GetRuntime(c),field);return -1;
        }
        p=next+span;
    }
invalid:
    JS_ThrowTypeError(c,"Expected a valid form response");return -1;
}
static JSValue response_clone(JSContext *c,WebResponse *r,ByteStream *s){
    JSValue obj=response_object(c,JS_UNDEFINED);
    if(JS_IsException(obj))return obj;
    WebResponse *copy=JS_GetOpaque(obj,response_class);
    copy->status=r->status;copy->kind=r->kind;copy->redirected=r->redirected;
    JS_FreeValue(c,copy->phrase);copy->phrase=JS_DupValue(c,r->phrase);
    JS_FreeValue(c,copy->url);copy->url=JS_DupValue(c,r->url);
    copy->headers=headers_make(c,JS_UNDEFINED,JS_UNDEFINED,HD_FREE);
    if(JS_IsException(copy->headers))goto fail;
    HttpFields *from=JS_GetOpaque(r->headers,headers_class),*to=JS_GetOpaque(copy->headers,headers_class);
    for(unsigned i=0;i<from->fields.count;i++){
        QueryPair entry=from->fields.items[i];
        if(headers_ascii(c,to,entry.key.p,entry.value.p))goto fail;
    }
    to->guard=from->guard;
    if(s&&!s->bytes){
        JSValue pair[2];
        if(tee_split(c,r->stream,pair,2,1))goto fail;
        JS_FreeValue(c,r->stream);
        r->stream=pair[0];copy->stream=pair[1];
    }else if(s){
        copy->stream=byte_stream_make(c,s->bytes);
        if(JS_IsException(copy->stream))goto fail;
    }
    return obj;
fail:
    JS_FreeValue(c,obj);return JS_EXCEPTION;
}
static JSValue response_convert(JSContext *c,WebResponse *r,Payload *data,int key){
    JSValue result;
    if(key==READ_BLOB||key==READ_FORM){
        HttpFields *h=JS_GetOpaque(r->headers,headers_class);
        const char *mime=headers_find(h,"content-type");
        if(key==READ_BLOB)result=blob_object(c,JS_UNDEFINED,data,mime);
        else{
            result=JS_CallConstructor(c,form_constructor,0,NULL);
            if(!JS_IsException(result)){
                Query *q=JS_GetOpaque(result,params_class);
                if(form_parse(c,q,mime,data)){JS_FreeValue(c,result);result=JS_EXCEPTION;}
            }
        }
    }else result=payload_read(c,data,key);
    return result;
}
/* This holder remains live while a read promise is pending and never
 * crosses the process boundary. A rejection unwinds the whole chain. */
typedef struct {
    JSValue owner,reader;
    Payload *payload;
    unsigned chunks;
    int mode;
} CollectBody;
static JSClassID collect_class;
static void collect_body_free(JSRuntime *rt,JSValue self){
    CollectBody *b=JS_GetOpaque(self,collect_class);if(!b)return;
    JS_FreeValueRT(rt,b->reader);JS_FreeValueRT(rt,b->owner);
    payload_drop(rt,b->payload);js_free_rt(rt,b);
}
static void collect_body_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    CollectBody *b=JS_GetOpaque(self,collect_class);if(!b)return;
    JS_MarkValue(rt,b->reader,mark);JS_MarkValue(rt,b->owner,mark);
}
static JSValue collect_body_next(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int failed,JSValue *state){
    (void)self;
    if(!argc)return JS_ThrowTypeError(c,"Missing stream result");
    if(failed)return JS_Throw(c,JS_DupValue(c,argv[0]));
    CollectBody *b=JS_GetOpaque2(c,state[0],collect_class);if(!b)return JS_EXCEPTION;
    WebResponse *r=JS_GetOpaque2(c,b->owner,response_class);if(!r)return JS_EXCEPTION;
    JSValue end=JS_GetPropertyStr(c,argv[0],"done");if(JS_IsException(end))return end;
    int done=JS_ToBool(c,end);JS_FreeValue(c,end);
    if(done)return response_convert(c,r,b->payload,b->mode);
    if(++b->chunks>STREAM_QUEUE_MAX)return JS_ThrowRangeError(c,"Too many chunks");
    JSValue chunk=JS_GetPropertyStr(c,argv[0],"value");if(JS_IsException(chunk))return chunk;
    if(JS_GetClassID(chunk)!=uint8_class){
        JS_FreeValue(c,chunk);return JS_ThrowTypeError(c,"A response stream must supply Uint8Array chunks");
    }
    int bad=payload_value(c,&b->payload,chunk,NULL);JS_FreeValue(c,chunk);if(bad)return JS_EXCEPTION;
    ByteReader *reader=JS_GetOpaque2(c,b->reader,byte_reader_class);
    if(!reader)return JS_EXCEPTION;
    return byte_then(c,byte_read(c,reader),collect_body_next,0,state[0]);
}
static JSValue response_drain(JSContext *c,JSValueConst owner,WebResponse *r,int mode){
    JSValue obj=JS_NewObjectClass(c,collect_class);if(JS_IsException(obj))return obj;
    CollectBody *b=js_mallocz(c,sizeof *b);
    if(!b){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,b);b->owner=JS_DupValue(c,owner);b->mode=mode;
    b->reader=byte_lock(c,r->stream);
    if(JS_IsException(b->reader)){JS_FreeValue(c,obj);return settled(c,JS_EXCEPTION);}
    ByteReader *reader=JS_GetOpaque(b->reader,byte_reader_class);
    JSValue result=byte_then(c,byte_read(c,reader),collect_body_next,0,obj);
    JS_FreeValue(c,obj);return result;
}
static JSValue response_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;
    WebResponse *r=JS_GetOpaque2(c,self,response_class);
    if(!r)return key<0?JS_EXCEPTION:settled(c,JS_EXCEPTION);
    ByteStream *s=JS_GetOpaque(r->stream,byte_stream_class);
    if(s&&(s->disturbed||s->locked))return key<0?JS_ThrowTypeError(c,"Body already in use"):body_reject(c,"Body already in use");
    if(key<0)return response_clone(c,r,s);
    if(s&&!s->bytes)return response_drain(c,self,r,key);
    if(s)s->disturbed=s->closed=s->locked=1;
    return settled(c,response_convert(c,r,s?s->bytes:NULL,key));
}
static int responses_begin(JSContext *c,JSValueConst global){
    const JSClassDef cls={.class_name="Response",.finalizer=response_free,.gc_mark=response_mark};
    const JSClassDef collector={.class_name="ResponseConsumer",.finalizer=collect_body_free,.gc_mark=collect_body_mark};
    JS_NewClassID(&collect_class);
    if(JS_NewClass(JS_GetRuntime(c),collect_class,&collector))return -1;
    JS_NewClassID(&response_class);
    if(JS_NewClass(JS_GetRuntime(c),response_class,&cls))return -1;
    JSValue p=JS_NewObject(c);JS_SetClassProto(c,response_class,JS_DupValue(c,p));
    JSValue ctor=JS_NewCFunctionMagic(c,response_new,"Response",0,JS_CFUNC_constructor_magic,0);
    if(JS_SetConstructor(c,ctor,p)<0){JS_FreeValue(c,ctor);JS_FreeValue(c,p);return -1;}
    web_label(c,global,p,"Response");
    const char *props[]={"type","url","redirected","status","ok","statusText","headers","body","bodyUsed"};
    for(unsigned i=0;i<G_N_ELEMENTS(props);i++)media_getset(c,p,props[i],response_get,i,0);
    const char *readers[]={"text","arrayBuffer","bytes","json","blob","formData"};
    for(unsigned i=0;i<G_N_ELEMENTS(readers);i++)method(c,p,readers[i],response_call,0,i);
    method(c,p,"clone",response_call,0,-1);
    method(c,ctor,"json",response_new,1,RESP_JSON);method(c,ctor,"error",response_new,0,RESP_ERROR);
    method(c,ctor,"redirect",response_new,1,RESP_REDIRECT);
    JS_FreeValue(c,p);return JS_SetPropertyStr(c,global,"Response",ctor)<0?-1:0;
}
#endif
