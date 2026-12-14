#ifndef LILT_WEB_HEADERS_H
#define LILT_WEB_HEADERS_H
/* In-memory Fetch Headers. Creating one grants no native request rights.
 * Sorted lowercase rows, combining duplicates except for Set-Cookie. */
typedef struct {Query fields;int guard;} HttpFields;
static JSClassID headers_class,headers_iter_class;
enum {HD_FREE,HD_RESPONSE,HD_IMMUTABLE,HD_REQUEST,HD_SIMPLE};
enum {HD_APPEND,HD_SET,HD_DELETE,HD_GET,HD_HAS,HD_COOKIES};
static void headers_free(JSRuntime *rt,JSValue self){
    HttpFields *h=JS_GetOpaque(self,headers_class);if(!h)return;
    for(unsigned i=0;i<h->fields.count;i++)query_dispose(rt,h->fields.items[i]);
    js_free_rt(rt,h->fields.items);js_free_rt(rt,h);
}
static int http_byte_string(const QueryText *value,int status){
    size_t i=0;
    while(i<value->n){
        unsigned byte=(uint8_t)value->p[i++];
        if(!byte||byte==10||byte==13||(status&&((byte<32&&byte!=9)||byte==127)))return 0;
        /* Valid UTF-8 storage. ByteString permits only U+0000 to U+00FF. */
        if(byte>=128){
            if((byte!=194&&byte!=195)||i==value->n)return 0;
            i++;
        }
    }
    return 1;
}
static int http_key(JSContext *c,QueryText *q){
    for(size_t i=0;i<q->n;i++){
        unsigned b=(uint8_t)q->p[i];
        if(!b||(!g_ascii_isalnum(b)&&!strchr("!#$%&'*+-.^_\x60|~",b)))goto invalid;
        q->p[i]=g_ascii_tolower(b);
    }
    if(q->n)return 0;
invalid:
    JS_ThrowTypeError(c,"Invalid header name");return -1;
}
static int http_value(JSContext *c,QueryText *q){
    size_t left=0,stop=q->n;
    while(left<stop&&q->p[left]&&strchr(" \r\n\t",q->p[left]))left++;
    while(stop>left&&q->p[stop-1]&&strchr(" \r\n\t",q->p[stop-1]))stop--;
    q->n=stop-left;if(left)memmove(q->p,q->p+left,q->n);
    q->p[q->n]=0;
    if(http_byte_string(q,0))return 0;
    JS_ThrowTypeError(c,"Invalid header value");return -1;
}
static unsigned headers_at(const Query *q,const char *key){
    unsigned lo=0,hi=q->count;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        if(strcmp(q->items[mid].key.p,key)<0)lo=mid+1;else hi=mid;
    }
    return lo;
}
static const char *headers_find(const HttpFields *h,const char *key){
    const Query *q=&h->fields;
    unsigned pos=headers_at(q,key);
    return pos<q->count&&!strcmp(q->items[pos].key.p,key)?q->items[pos].value.p:NULL;
}
/* Request guard from Fetch. It applies to the life of a header object,
 * including mutation after Request construction. This is independent of
 * host policy: these in-memory rows are never treated as transport policy. */
static int request_bad_method(const char *s,size_t n){
    return (n==7&&!g_ascii_strncasecmp(s,"CONNECT",7))||
           (n==5&&!g_ascii_strncasecmp(s,"TRACE",5))||
           (n==5&&!g_ascii_strncasecmp(s,"TRACK",5));
}
static int request_forbidden(const char *key,const char *value){
    static const char *const quiet[]={
        "accept-charset","accept-encoding","access-control-request-headers",
        "access-control-request-method","connection","content-length","cookie",
        "cookie2","date","dnt","expect","host","keep-alive","origin","referer",
        "set-cookie","te","trailer","transfer-encoding","upgrade","via",NULL};
    for(unsigned i=0;quiet[i];i++)if(!strcmp(key,quiet[i]))return 1;
    if(g_str_has_prefix(key,"proxy-")||g_str_has_prefix(key,"sec-"))return 1;
    if(!value||(strcmp(key,"x-http-method")&&strcmp(key,"x-http-method-override")&&
       strcmp(key,"x-method-override")))return 0;
    for(const char *start=value;*start;){
        start+=strspn(start," \t");
        const char *next=start+strcspn(start,","),*end=next;
        while(end>start&&(end[-1]==' '||end[-1]=='\t'))end--;
        if(request_bad_method(start,(size_t)(end-start)))return 1;
        start=next+(*next!=0);
    }
    return 0;
}
static int request_simple(const char *key,const char *value){
    int accept=!strcmp(key,"accept"),typed=!strcmp(key,"content-type");
    if(!accept&&!typed&&strcmp(key,"accept-language")&&strcmp(key,"content-language"))return 0;
    if(!value)return 1;
    unsigned n=0;
    for(const unsigned char *p=(const unsigned char *)value;*p;p++){
        if((*p&0xc0)==0x80)continue;
        if(++n>128)return 0; /* ByteString stored as UTF-8 */
        if(accept||typed){
            if((*p<32&&*p!=9)||*p==127||strchr("\"():<>?@[\\]{}",*p))return 0;
        }else if(!g_ascii_isalnum(*p)&&!strchr(" *,-.;=",*p))return 0;
    }
    if(!typed)return 1;
    size_t len=strcspn(value,";");
    while(len&&(value[len-1]==' '||value[len-1]=='\t'))len--;
    static const char *const allowed[]={"text/plain","multipart/form-data","application/x-www-form-urlencoded",NULL};
    for(unsigned i=0;allowed[i];i++)if(strlen(allowed[i])==len&&!g_ascii_strncasecmp(value,allowed[i],len))return 1;
    return 0;
}
static int headers_modify(JSContext *c,HttpFields *h,QueryPair *pair,int mode){
    if(http_key(c,&pair->key)||(mode!=HD_DELETE&&http_value(c,&pair->value)))return -1;
    if(h->guard==HD_IMMUTABLE){JS_ThrowTypeError(c,"Immutable headers");return -1;}
    const char *key=pair->key.p;
    if(h->guard==HD_REQUEST||h->guard==HD_SIMPLE){
        const char *value=mode==HD_DELETE?NULL:pair->value.p;
        if(request_forbidden(key,value))return 0;
        if(h->guard==HD_SIMPLE){
            if(!request_simple(key,value))return 0;
            const char *prior=mode==HD_APPEND?headers_find(h,key):NULL;
            if(prior){
                if(strlen(prior)+pair->value.n+2>256)return 0;
                char combined[257];g_snprintf(combined,sizeof combined,"%s, %s",prior,value);
                if(!request_simple(key,combined))return 0;
            }
        }
    }
    int cookie=!strcmp(key,"set-cookie");
    if(h->guard==HD_RESPONSE&&(cookie||!strcmp(key,"set-cookie2")))return 0;
    Query *q=&h->fields;
    unsigned pos=headers_at(q,key),end=pos;
    while(end<q->count&&!strcmp(q->items[end].key.p,key))end++;
    if(mode==HD_APPEND&&pos!=end&&!cookie){
        QueryText *text=&q->items[pos].value;
        size_t add=pair->value.n+2;
        if(add>QUERY_LIMIT-q->bytes){JS_ThrowRangeError(c,"Headers too large");return -1;}
        char *next=js_realloc(c,text->p,text->n+add+1);
        if(!next)return -1;
        memcpy(next+text->n,", ",2);
        memcpy(next+text->n+2,pair->value.p,pair->value.n+1);
        text->p=next;text->n+=add;q->bytes+=add;return 0;
    }
    if(mode!=HD_APPEND&&end>pos){
        size_t bytes=q->bytes;
        for(unsigned i=pos;i<end;i++)bytes-=q->items[i].key.n+q->items[i].value.n;
        if(mode==HD_SET&&pair->key.n+pair->value.n>QUERY_LIMIT-bytes){
            JS_ThrowRangeError(c,"Headers too large");return -1;
        }
        for(unsigned i=pos;i<end;i++)query_dispose(JS_GetRuntime(c),q->items[i]);
        memmove(q->items+pos,q->items+end,(q->count-end)*sizeof *q->items);
        q->bytes=bytes;q->count-=end-pos;
    }
    if(mode==HD_DELETE)return 0;
    if(mode==HD_APPEND)pos=end;
    if(query_add(c,q,pair))return -1;
    QueryPair added=q->items[q->count-1];
    memmove(q->items+pos+1,q->items+pos,(q->count-pos-1)*sizeof *q->items);
    q->items[pos]=added;return 0;
}
static int headers_ascii(JSContext *c,HttpFields *h,const char *name,const char *value){
    QueryPair pair={0};
    int rc=query_utf8(c,&pair.key,name,strlen(name),0)||query_utf8(c,&pair.value,value,strlen(value),0)||
        headers_modify(c,h,&pair,HD_APPEND);
    query_dispose(JS_GetRuntime(c),pair);return rc?-1:0;
}
static JSValue headers_make(JSContext *c,JSValueConst proto,JSValueConst source,int guard){
    JSValue obj=JS_IsUndefined(proto)?JS_NewObjectClass(c,headers_class):JS_NewObjectProtoClass(c,proto,headers_class);
    if(JS_IsException(obj))return JS_EXCEPTION;
    HttpFields *h=js_mallocz(c,sizeof *h);
    if(!h){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    JS_SetOpaque(obj,h);h->guard=guard;
    if(JS_IsUndefined(source))return obj;
    if(!JS_IsObject(source)){JS_FreeValue(c,obj);return JS_ThrowTypeError(c,"Expected headers");}
    Query raw={0};
    JSValue sym=JS_GetProperty(c,source,params_it);
    int failed=JS_IsException(sym);
    if(!failed){
        if(JS_IsNull(sym)||JS_IsUndefined(sym))failed=query_record(c,&raw,source);
        else if(JS_IsFunction(c,sym))failed=query_pairs(c,&raw,source);
        else{JS_ThrowTypeError(c,"Expected iterable headers");failed=1;}
    }
    JS_FreeValue(c,sym);
    for(unsigned i=0;i<raw.count&&!failed;i++)failed=headers_modify(c,h,&raw.items[i],HD_APPEND);
    query_clear(c,&raw);
    if(failed){JS_FreeValue(c,obj);return JS_EXCEPTION;}
    return obj;
}
static JSValue headers_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int magic){
    (void)magic;
    JSValue proto=JS_GetPropertyStr(c,target,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue obj=headers_make(c,proto,argc?argv[0]:JS_UNDEFINED,HD_FREE);JS_FreeValue(c,proto);
    return obj;
}
static JSValue headers_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    HttpFields *h=JS_GetOpaque2(c,self,headers_class);if(!h)return JS_EXCEPTION;
    Query *q=&h->fields;
    if(op==HD_COOKIES){
        JSValue out=JS_NewArray(c);
        if(JS_IsException(out))return out;
        unsigned first=headers_at(q,"set-cookie");
        for(unsigned i=first;i<q->count&&!strcmp(q->items[i].key.p,"set-cookie");i++)
            if(JS_DefinePropertyValueUint32(c,out,i-first,query_string(c,q->items[i].value),JS_PROP_C_W_E)<0){
                JS_FreeValue(c,out);return JS_EXCEPTION;
            }
        return out;
    }
    int need=op<HD_DELETE?2:1;
    if(argc<need)return JS_ThrowTypeError(c,"Missing Headers arguments");
    QueryPair pair={0};JSValue result=JS_UNDEFINED;
    if(query_text(c,&pair.key,argv[0])||(need==2&&query_text(c,&pair.value,argv[1])))result=JS_EXCEPTION;
    else if(op<=HD_DELETE){
        if(headers_modify(c,h,&pair,op))result=JS_EXCEPTION;
    }else if(http_key(c,&pair.key))result=JS_EXCEPTION;
    else{
        const char *key=pair.key.p,*value=headers_find(h,key);
        if(op==HD_HAS)result=JS_NewBool(c,value!=NULL);
        else if(!value)result=JS_NULL;
        else if(strcmp(key,"set-cookie"))result=JS_NewString(c,value);
        else{
            unsigned first=headers_at(q,key);size_t n=0;
            char *out=js_malloc(c,q->bytes+2*q->count+1);
            if(!out)result=JS_EXCEPTION;
            else{
                for(unsigned i=first;i<q->count&&!strcmp(q->items[i].key.p,key);i++){
                    if(i>first){memcpy(out+n,", ",2);n+=2;}
                    QueryText v=q->items[i].value;memcpy(out+n,v.p,v.n);n+=v.n;
                }
                result=JS_NewStringLen(c,out,n);js_free(c,out);
            }
        }
    }
    query_dispose(JS_GetRuntime(c),pair);return result;
}
static JSValue headers_iter(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    HttpFields *h=JS_GetOpaque2(c,self,headers_class);
    return h?pair_iterate(c,self,argc,argv,mode,&h->fields,headers_iter_class):JS_EXCEPTION;
}
static JSValue headers_next(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    return pair_next(c,self,argc,argv,mode,headers_iter_class);
}
static void web_label(JSContext *c,JSValueConst global,JSValueConst prototype,const char *label){
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);
    JS_DefinePropertyValue(c,prototype,key,JS_NewString(c,label),JS_PROP_CONFIGURABLE);
    JS_FreeAtom(c,key);JS_FreeValue(c,tag);JS_FreeValue(c,sym);
}
static int headers_begin(JSContext *c,JSValueConst global){
    const JSClassDef hc={.class_name="Headers",.finalizer=headers_free};
    const JSClassDef hi={.class_name="Headers Iterator",.finalizer=query_iter_finish,.gc_mark=query_iter_mark};
    JS_NewClassID(&headers_class);JS_NewClassID(&headers_iter_class);
    if(JS_NewClass(JS_GetRuntime(c),headers_class,&hc)||JS_NewClass(JS_GetRuntime(c),headers_iter_class,&hi))return -1;
    JSValue p=JS_NewObject(c),ip=JS_NewObject(c);
    JS_SetClassProto(c,headers_class,JS_DupValue(c,p));JS_SetClassProto(c,headers_iter_class,JS_DupValue(c,ip));
    JSValue cls=JS_NewCFunctionMagic(c,headers_new,"Headers",0,JS_CFUNC_constructor_magic,0);
    if(JS_SetConstructor(c,cls,p)<0){JS_FreeValue(c,cls);JS_FreeValue(c,ip);JS_FreeValue(c,p);return -1;}
    const char *methods[]={"append","set","delete","get","has","getSetCookie"};
    for(int i=0;i<6;i++)method(c,p,methods[i],headers_call,i<2?2:i==HD_COOKIES?0:1,i);
    const char *iters[]={"keys","values","entries","forEach"};
    for(int i=0;i<4;i++)method(c,p,iters[i],headers_iter,i==3,i);
    JS_DefinePropertyValue(c,p,params_it,JS_GetPropertyStr(c,p,"entries"),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    method(c,ip,"next",headers_next,0,0);
    JS_DefinePropertyValue(c,ip,params_it,JS_NewCFunctionMagic(c,headers_next,"[Symbol.iterator]",0,JS_CFUNC_generic_magic,1),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    web_label(c,global,p,"Headers");web_label(c,global,ip,"Headers Iterator");
    JS_FreeValue(c,p);JS_FreeValue(c,ip);return JS_SetPropertyStr(c,global,"Headers",cls)<0?-1:0;
}
#endif
