#ifndef LILT_URL_PARAMS_H
#define LILT_URL_PARAMS_H
/* URL Standard: application/x-www-form-urlencoded and URLSearchParams.
 * Lists preserve order and duplicate names. A token may contain UTF-8 NUL;
 * every comparison, decoder and serializer therefore carries a byte length.
 * All list storage is charged to QuickJS's isolated realm memory budget. */
enum { QUERY_COUNT=2048, QUERY_LIMIT=131072 };
typedef struct {char *p;size_t n;} QueryText;
typedef struct {QueryText key,value;} QueryPair;
typedef struct {JSValue owner;QueryPair *items;unsigned count,capacity;size_t bytes;int form;} Query;
typedef struct {JSValue owner;Query *pairs;unsigned index;int mode,done;} QueryIter;
static JSClassID params_class,params_iter_class;
static JSAtom params_it;
static JSValue params_from,params_array;
static int query_equal(QueryText a,QueryText b){
    return a.n==b.n&&(!a.n||!memcmp(a.p,b.p,a.n));
}
static void query_dispose(JSRuntime *rt,QueryPair p){
    js_free_rt(rt,p.key.p);js_free_rt(rt,p.value.p);
}
static void query_finish(JSRuntime *rt,JSValue self){
    Query *q=JS_GetOpaque(self,params_class);
    if(q){
        for(unsigned i=0;i<q->count;i++)query_dispose(rt,q->items[i]);
        JS_FreeValueRT(rt,q->owner);js_free_rt(rt,q->items);js_free_rt(rt,q);
    }
}
static void query_iter_finish(JSRuntime *rt,JSValue self){
    QueryIter *it=JS_GetOpaque(self,JS_GetClassID(self));
    if(it){JS_FreeValueRT(rt,it->owner);js_free_rt(rt,it);}
}
static void query_iter_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    QueryIter *it=JS_GetOpaque(self,JS_GetClassID(self));
    if(it)JS_MarkValue(rt,it->owner,mark);
}
static int query_hex(unsigned char c){
    if(c>='0'&&c<='9')return c-'0';
    c=(unsigned char)(c|32);
    return c>='a'&&c<='f'?c-'a'+10:-1;
}
/* Decode UTF-8 using replacement mode (no BOM stripping). A leading byte
 * followed by a missing continuation yields one replacement for that prefix;
 * an out-of-range second byte is reprocessed as a new sequence. */
static int query_utf8(JSContext *c,QueryText *s,const char *p,size_t n,int usv){
    if(n>QUERY_LIMIT){JS_ThrowRangeError(c,"Query value too long");return -1;}
    char *out=js_malloc(c,3*n+1);if(!out)return -1;
    size_t pos=0,w=0;
    while(pos<n){
        size_t start=pos;
        unsigned a=(unsigned char)p[pos++];
        if(a<0x80){out[w++]=(char)a;continue;}
        unsigned need=a>=0xc2&&a<=0xdf?1:a>=0xe0&&a<=0xef?2:a>=0xf0&&a<=0xf4?3:0;
        unsigned lo=a==0xe0?0xa0:a==0xf0?0x90:0x80;
        unsigned hi=a==0xed?0x9f:a==0xf4?0x8f:0xbf;
        if(usv&&a==0xed&&pos+1<n&&((unsigned char)p[pos]&0xe0)==0xa0&&
            ((unsigned char)p[pos+1]&0xc0)==0x80){
            pos+=2;need=0;
        }
        unsigned i=0;
        while(i<need&&pos<n){
            unsigned b=(unsigned char)p[pos];
            if(b<lo||b>hi)break;
            pos++;i++;lo=0x80;hi=0xbf;
        }
        if(!need||i<need){memcpy(out+w,"\xef\xbf\xbd",3);w+=3;}
        else{memcpy(out+w,p+start,pos-start);w+=pos-start;}
    }
    out[w]=0;s->p=out;s->n=w;return 0;
}
static int query_text(JSContext *c,QueryText *s,JSValueConst value){
    size_t n=0;const char *raw=JS_ToCStringLen(c,&n,value);
    if(!raw)return -1;
    int rc=query_utf8(c,s,raw,n,1);JS_FreeCString(c,raw);return rc;
}
static int query_decode(JSContext *c,QueryText *s,const char *p,size_t len){
    char *out=js_malloc(c,len+1);if(!out)return -1;
    size_t w=0;
    for(size_t i=0;i<len;i++){
        if(p[i]=='%'&&i+2<len){
            int a=query_hex((unsigned char)p[i+1]),b=query_hex((unsigned char)p[i+2]);
            if(a>=0&&b>=0){out[w++]=(char)((a<<4)|b);i+=2;continue;}
        }
        out[w++]=p[i]=='+'?' ':p[i];
    }
    int rc=query_utf8(c,s,out,w,0);js_free(c,out);return rc;
}
static void query_encode(char *buf,size_t *at,QueryText t){
    static const char hex[]="0123456789ABCDEF";
    for(size_t k=0;k<t.n;k++){
        unsigned b=(unsigned char)t.p[k];
        if(b==' ')buf[(*at)++]='+';
        else if((b>='0'&&b<='9')||(b>='A'&&b<='Z')||(b>='a'&&b<='z')||
            b=='*'||b=='-'||b=='.'||b=='_')buf[(*at)++]=(char)b;
        else {buf[(*at)++]='%';buf[(*at)++]=hex[b>>4];buf[(*at)++]=hex[b&15];}
    }
}
static JSValue query_format(JSContext *c,const Query *q){
    char *out=js_malloc(c,3*q->bytes+2*q->count+1);if(!out)return JS_EXCEPTION;
    size_t w=0;
    for(unsigned i=0;i<q->count;i++){
        if(i)out[w++]='&';
        query_encode(out,&w,q->items[i].key);out[w++]='=';
        query_encode(out,&w,q->items[i].value);
    }
    JSValue s=JS_NewStringLen(c,out,w);js_free(c,out);return s;
}
static int query_add(JSContext *c,Query *q,QueryPair *pair){
    size_t bytes=q->bytes+pair->key.n+pair->value.n;
    if(bytes>QUERY_LIMIT||q->count>=QUERY_COUNT){JS_ThrowRangeError(c,"Query limit");return -1;}
    if(q->count==q->capacity){
        unsigned next=q->capacity?2*q->capacity:8;
        QueryPair *v=js_realloc(c,q->items,next*sizeof *v);
        if(!v)return -1;
        q->items=v;q->capacity=next;
    }
    q->items[q->count++]=*pair;*pair=(QueryPair){0};q->bytes=bytes;return 0;
}
static int query_parse_raw(JSContext *c,Query *q,const QueryText text,int skip_question){
    const char *p=text.p,*end=p+text.n;
    if(skip_question&&p<end&&*p=='?')p++;
    while(p<end){
        const char *stop=memchr(p,'&',(size_t)(end-p));if(!stop)stop=end;
        if(stop!=p){
            const char *mark=memchr(p,'=',(size_t)(stop-p));if(!mark)mark=stop;
            const char *value=mark<stop?mark+1:stop;
            QueryPair pair={0};
            if(query_decode(c,&pair.key,p,(size_t)(mark-p))||
               query_decode(c,&pair.value,value,(size_t)(stop-value))||
               query_add(c,q,&pair)){
                query_dispose(JS_GetRuntime(c),pair);return -1;
            }
        }
        p=stop<end?stop+1:end;
    }
    return 0;
}
static int query_input(JSContext *c,Query *q,JSValueConst k,JSValueConst v){
    QueryPair item={0};
    if(query_text(c,&item.key,k)||query_text(c,&item.value,v)||query_add(c,q,&item)){
        query_dispose(JS_GetRuntime(c),item);return -1;
    }
    return 0;
}
static JSValue query_sequence(JSContext *c,JSValueConst obj,unsigned *len){
    JSValue arr=JS_Call(c,params_from,params_array,1,&obj);
    if(JS_IsException(arr))return arr;
    JSValue n=JS_GetPropertyStr(c,arr,"length");uint32_t size=0;
    int err=JS_IsException(n)||JS_ToUint32(c,&size,n)<0;JS_FreeValue(c,n);
    if(err||size>QUERY_COUNT){
        JS_FreeValue(c,arr);if(!err)JS_ThrowRangeError(c,"Too many entries");return JS_EXCEPTION;
    }
    *len=size;return arr;
}
static int query_pairs(JSContext *c,Query *q,JSValueConst obj){
    unsigned len=0;JSValue arr=query_sequence(c,obj,&len);
    if(JS_IsException(arr))return -1;
    int err=0;
    for(unsigned i=0;i<len&&!err;i++){
        JSValue item=JS_GetPropertyUint32(c,arr,i);
        if(JS_IsException(item)){err=1;break;}
        if(!JS_IsObject(item)){
            JS_FreeValue(c,item);JS_ThrowTypeError(c,"Expected a name-value sequence");err=1;break;
        }
        JSValue it=JS_GetProperty(c,item,params_it);
        if(!JS_IsFunction(c,it)){
            if(!JS_IsException(it))JS_ThrowTypeError(c,"Expected a name-value sequence");
            JS_FreeValue(c,item);JS_FreeValue(c,it);err=1;break;
        }
        JS_FreeValue(c,it);
        unsigned n=0;JSValue pair=query_sequence(c,item,&n);JS_FreeValue(c,item);
        if(JS_IsException(pair)){err=1;break;}
        if(n!=2){
            JS_FreeValue(c,pair);JS_ThrowTypeError(c,"Expected two entries");err=1;break;
        }
        JSValue a=JS_GetPropertyUint32(c,pair,0),b=JS_GetPropertyUint32(c,pair,1);
        err=JS_IsException(a)||JS_IsException(b)||query_input(c,q,a,b);
        JS_FreeValue(c,a);JS_FreeValue(c,b);JS_FreeValue(c,pair);
    }
    JS_FreeValue(c,arr);return err?-1:0;
}
static int query_record(JSContext *c,Query *q,JSValueConst obj){
    uint32_t n=0;JSPropertyEnum *keys=NULL;
    if(JS_GetOwnPropertyNames(c,&keys,&n,obj,JS_GPN_ENUM_ONLY|JS_GPN_STRING_MASK|JS_GPN_SYMBOL_MASK)<0)return -1;
    int err=0;
    if(n>QUERY_COUNT){JS_ThrowRangeError(c,"Too many fields");err=1;}
    for(uint32_t i=0;i<n&&!err;i++){
        JSValue k=JS_AtomToValue(c,keys[i].atom),v=JS_GetProperty(c,obj,keys[i].atom);
        QueryPair pair={0};
        err=JS_IsException(k)||JS_IsException(v)||query_text(c,&pair.key,k)||query_text(c,&pair.value,v);
        JS_FreeValue(c,k);JS_FreeValue(c,v);
        if(!err){
            /* Web IDL record keys are USVStrings. If conversion merges
             * keys, replace their value without changing insertion order. */
            unsigned j=0;
            while(j<q->count&&!query_equal(q->items[j].key,pair.key))j++;
            if(j==q->count)err=query_add(c,q,&pair);
            else{
                size_t next=q->bytes-q->items[j].value.n+pair.value.n;
                if(next>QUERY_LIMIT){JS_ThrowRangeError(c,"Query too large");err=1;}
                else{
                    js_free(c,q->items[j].value.p);q->items[j].value=pair.value;
                    pair.value=(QueryText){0};q->bytes=next;
                }
            }
        }
        query_dispose(JS_GetRuntime(c),pair);
    }
    JS_FreePropertyEnum(c,keys,n);return err?-1:0;
}
static JSValue params_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int mode){
    (void)mode;
    JSValue proto=JS_GetPropertyStr(c,target,"prototype");
    if(JS_IsException(proto))return JS_EXCEPTION;
    JSValue self=JS_NewObjectProtoClass(c,proto,params_class);JS_FreeValue(c,proto);
    if(JS_IsException(self))return self;
    Query *q=js_mallocz(c,sizeof *q);if(!q){JS_FreeValue(c,self);return JS_EXCEPTION;}
    JS_SetOpaque(self,q);q->owner=JS_UNDEFINED;q->form=mode==1;
    if(!argc||JS_IsUndefined(argv[0]))return self;
    if(mode==1){JS_FreeValue(c,self);return JS_ThrowTypeError(c,"Automatic form population is unavailable");}
    JSValueConst obj=argv[0];int failed=0;
    if(JS_IsObject(obj)){
        JSValue it=JS_GetProperty(c,obj,params_it);
        if(JS_IsException(it))failed=1;
        else if(JS_IsNull(it)||JS_IsUndefined(it))failed=query_record(c,q,obj);
        else if(JS_IsFunction(c,it))failed=query_pairs(c,q,obj);
        else{JS_ThrowTypeError(c,"Expected an iterator");failed=1;}
        JS_FreeValue(c,it);
    }else{
        QueryText text={0};
        failed=query_text(c,&text,obj)||query_parse_raw(c,q,text,1);js_free(c,text.p);
    }
    if(failed){JS_FreeValue(c,self);return JS_EXCEPTION;}
    return self;
}
/* UTF-16 code unit order: scalar values above U+FFFF come after U+D7FF
 * and before U+E000. Within each range UTF-8 sorting agrees. */
static int query_compare(QueryText a,QueryText b){
    size_t n=a.n<b.n?a.n:b.n;
    for(size_t i=0;i<n;i++){
        unsigned x=(unsigned char)a.p[i],y=(unsigned char)b.p[i];
        if(x==y)continue;
        if(x>=0xf0&&(y==0xee||y==0xef))return -1;
        if(y>=0xf0&&(x==0xee||x==0xef))return 1;
        return x>y?1:-1;
    }
    return a.n>b.n?1:a.n<b.n?-1:0;
}
static int query_sort(JSContext *c,Query *q){
    if(q->count<2)return 0;
    QueryPair *tmp=js_malloc(c,q->count*sizeof *tmp);
    if(!tmp)return -1;
    for(unsigned size=1;size<q->count;size*=2){
        for(unsigned start=0;start<q->count;start+=size*2){
            unsigned mid=start+size<q->count?start+size:q->count;
            unsigned end=start+size*2<q->count?start+size*2:q->count;
            unsigned a=start,b=mid;
            for(unsigned i=start;i<end;i++){
                int left=b==end||(a<mid&&query_compare(q->items[a].key,q->items[b].key)<=0);
                tmp[i]=left?q->items[a++]:q->items[b++];
            }
        }
        memcpy(q->items,tmp,q->count*sizeof *tmp);
    }
    js_free(c,tmp);return 0;
}
static JSValue query_string(JSContext *c,QueryText t){return JS_NewStringLen(c,t.p,t.n);}
static int query_notify(JSContext *c,Query *q);
enum {QP_APPEND,QP_SET,QP_DEL,QP_HAS,QP_GET,QP_ALL,QP_SORT,QP_STRING,QP_COUNT};
static JSValue params_method(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    Query *q=JS_GetOpaque2(c,self,params_class);if(!q)return JS_EXCEPTION;
    if(mode==QP_STRING)return query_format(c,q);
    if(mode==QP_COUNT)return JS_NewUint32(c,q->count);
    if(mode==QP_SORT)return query_sort(c,q)||query_notify(c,q)?JS_EXCEPTION:JS_UNDEFINED;
    int two=mode==QP_APPEND||mode==QP_SET;
    if(!argc||(two&&argc<2))return JS_ThrowTypeError(c,"Missing parameter");
    int filter=(mode==QP_DEL||mode==QP_HAS)&&argc>1&&!JS_IsUndefined(argv[1]);
    QueryPair item={0};JSValue ret=JS_UNDEFINED;
    if(query_text(c,&item.key,argv[0])||((two||filter)&&query_text(c,&item.value,argv[1]))){
        ret=JS_EXCEPTION;goto done;
    }
    if(mode==QP_APPEND){
        if(query_add(c,q,&item)||query_notify(c,q))ret=JS_EXCEPTION;
        goto done;
    }
    if(mode==QP_HAS)ret=JS_FALSE;
    else if(mode==QP_GET)ret=JS_NULL;
    else if(mode==QP_ALL){ret=JS_NewArray(c);if(JS_IsException(ret))goto done;}
    unsigned pos=0,hits=0;
    for(unsigned i=0;i<q->count;i++){
        QueryPair pair=q->items[i];
        if(!query_equal(item.key,pair.key)||(filter&&!query_equal(item.value,pair.value))){
            if(mode==QP_SET||mode==QP_DEL)q->items[pos++]=pair;
            continue;
        }
        if(mode==QP_GET){ret=query_string(c,pair.value);break;}
        if(mode==QP_HAS){ret=JS_TRUE;break;}
        if(mode==QP_ALL){
            if(JS_DefinePropertyValueUint32(c,ret,hits++,query_string(c,pair.value),JS_PROP_C_W_E)<0){
                JS_FreeValue(c,ret);ret=JS_EXCEPTION;goto done;
            }
            continue;
        }
        if(mode==QP_SET&&!hits++){
            if(q->bytes-pair.value.n+item.value.n>QUERY_LIMIT){
                ret=JS_ThrowRangeError(c,"Query limit");goto done;
            }
            q->bytes=q->bytes-pair.value.n+item.value.n;
            js_free(c,pair.value.p);pair.value=item.value;item.value=(QueryText){0};
            q->items[pos++]=pair;
        }else{
            q->bytes-=pair.key.n+pair.value.n;
            query_dispose(JS_GetRuntime(c),pair);
        }
    }
    if(mode==QP_SET||mode==QP_DEL){
        q->count=pos;
        if((mode==QP_SET&&!hits&&query_add(c,q,&item))||query_notify(c,q))ret=JS_EXCEPTION;
    }
done:
    query_dispose(JS_GetRuntime(c),item);return ret;
}
/* The acquire-site owns the brand check. Keeping the owner live pins its
 * list object while an iterator re-reads mutable entries at each step. */
static JSValue pair_iterate(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode,Query *q,JSClassID klass){
    if(mode==3){
        if(!argc||!JS_IsFunction(c,argv[0]))return JS_ThrowTypeError(c,"Expected a callback");
        /* Re-read the count and tuple on each step; callbacks may edit this list. */
        for(unsigned i=0;i<q->count;i++){
            QueryPair pair=q->items[i];
            JSValue args[]={query_string(c,pair.value),query_string(c,pair.key),self};
            JSValue result=JS_IsException(args[0])||JS_IsException(args[1])?JS_EXCEPTION:
                JS_Call(c,argv[0],argc>1?argv[1]:JS_UNDEFINED,3,args);
            JS_FreeValue(c,args[0]);JS_FreeValue(c,args[1]);
            if(JS_IsException(result))return result;
            JS_FreeValue(c,result);
        }
        return JS_UNDEFINED;
    }
    JSValue it=JS_NewObjectClass(c,klass);if(JS_IsException(it))return it;
    QueryIter *data=js_mallocz(c,sizeof *data);
    if(!data){JS_FreeValue(c,it);return JS_EXCEPTION;}
    data->owner=JS_DupValue(c,self);data->pairs=q;data->mode=mode;JS_SetOpaque(it,data);
    return it;
}
static JSValue params_iter(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    Query *q=JS_GetOpaque2(c,self,params_class);
    return q?pair_iterate(c,self,argc,argv,mode,q,params_iter_class):JS_EXCEPTION;
}
static JSValue pair_next(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode,JSClassID klass){
    (void)argc;(void)argv;
    if(mode)return JS_DupValue(c,self);
    QueryIter *it=JS_GetOpaque2(c,self,klass);if(!it)return JS_EXCEPTION;
    Query *q=it->pairs;
    JSValue value=JS_UNDEFINED;
    if(it->index>=q->count)it->done=1;
    if(!it->done){
        QueryPair p=q->items[it->index++];
        if(it->mode<2)value=query_string(c,it->mode?p.value:p.key);
        else{
            value=JS_NewArray(c);
            if(JS_IsException(value))return JS_EXCEPTION;
            if(JS_DefinePropertyValueUint32(c,value,0,query_string(c,p.key),JS_PROP_C_W_E)<0||
               JS_DefinePropertyValueUint32(c,value,1,query_string(c,p.value),JS_PROP_C_W_E)<0){
                JS_FreeValue(c,value);return JS_EXCEPTION;
            }
        }
    }
    if(JS_IsException(value))return value;
    JSValue result=JS_NewObject(c);
    if(JS_IsException(result)){JS_FreeValue(c,value);return result;}
    JS_DefinePropertyValueStr(c,result,"value",value,JS_PROP_C_W_E);
    JS_DefinePropertyValueStr(c,result,"done",JS_NewBool(c,it->done),JS_PROP_C_W_E);
    return result;
}
static JSValue params_next(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    return pair_next(c,self,argc,argv,mode,params_iter_class);
}
static void query_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    Query *q=JS_GetOpaque(self,params_class);if(q)JS_MarkValue(rt,q->owner,mark);
}
static int params_begin(JSContext *c,JSValueConst global){
    const JSClassDef pc={.class_name="URLSearchParams",.finalizer=query_finish,.gc_mark=query_mark};
    const JSClassDef ic={.class_name="URLSearchParams Iterator",.finalizer=query_iter_finish,.gc_mark=query_iter_mark};
    JS_NewClassID(&params_class);JS_NewClassID(&params_iter_class);
    if(JS_NewClass(JS_GetRuntime(c),params_class,&pc)||JS_NewClass(JS_GetRuntime(c),params_iter_class,&ic))return -1;
    JSValue p=JS_NewObject(c),ip=JS_NewObject(c);
    JS_SetClassProto(c,params_class,JS_DupValue(c,p));JS_SetClassProto(c,params_iter_class,JS_DupValue(c,ip));
    params_array=JS_GetPropertyStr(c,global,"Array");params_from=JS_GetPropertyStr(c,params_array,"from");
    JSValue cls=JS_NewCFunctionMagic(c,params_new,"URLSearchParams",0,JS_CFUNC_constructor_magic,0);
    int fail=JS_IsException(cls)||JS_SetConstructor(c,cls,p)<0;
    if(fail){JS_FreeValue(c,p);JS_FreeValue(c,ip);JS_FreeValue(c,cls);return -1;}
    JS_SetPropertyStr(c,global,"URLSearchParams",cls);
    const char *names[]={"append","set","delete","has","get","getAll","sort","toString"};
    for(int i=0;i<8;i++)method(c,p,names[i],params_method,i<2?2:i<6?1:0,i);
    JSAtom size=JS_NewAtom(c,"size");
    JS_DefinePropertyGetSet(c,p,size,JS_NewCFunctionMagic(c,params_method,"get size",0,JS_CFUNC_generic_magic,QP_COUNT),
        JS_UNDEFINED,JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE);
    JS_FreeAtom(c,size);
    const char *names2[]={"keys","values","entries","forEach"};
    for(int i=0;i<4;i++)method(c,p,names2[i],params_iter,i==3,i);
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol");
    JSValue it=JS_GetPropertyStr(c,sym,"iterator"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    params_it=JS_ValueToAtom(c,it);JSAtom label=JS_ValueToAtom(c,tag);
    JS_DefinePropertyValue(c,p,params_it,JS_GetPropertyStr(c,p,"entries"),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    JS_DefinePropertyValue(c,p,label,JS_NewString(c,"URLSearchParams"),JS_PROP_CONFIGURABLE);
    method(c,ip,"next",params_next,0,0);
    JS_DefinePropertyValue(c,ip,params_it,JS_NewCFunctionMagic(c,params_next,"[Symbol.iterator]",0,JS_CFUNC_generic_magic,1),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    JS_DefinePropertyValue(c,ip,label,JS_NewString(c,"URLSearchParams Iterator"),JS_PROP_CONFIGURABLE);
    /* FormData's string entries also form a live ordered list, but do
     * not expose URL serialization or sorting. No implicit file access. */
    JSValue form=JS_NewObject(c);
    JSValue form_ctor=JS_NewCFunctionMagic(c,params_new,"FormData",0,JS_CFUNC_constructor_magic,1);
    if(JS_SetConstructor(c,form_ctor,form)<0)return -1;
    for(int i=0;i<6;i++)method(c,form,names[i],params_method,i<2?2:1,i);
    for(int i=0;i<4;i++)method(c,form,names2[i],params_iter,i==3,i);
    JS_DefinePropertyValue(c,form,params_it,JS_GetPropertyStr(c,form,"entries"),JS_PROP_CONFIGURABLE|JS_PROP_WRITABLE);
    JS_DefinePropertyValue(c,form,label,JS_NewString(c,"FormData"),JS_PROP_CONFIGURABLE);
    JS_SetPropertyStr(c,global,"FormData",form_ctor);JS_FreeValue(c,form);
    JS_FreeAtom(c,label);JS_FreeValue(c,it);JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    JS_FreeValue(c,p);JS_FreeValue(c,ip);return 0;
}
static void params_end(JSContext *c){
    JS_FreeAtom(c,params_it);JS_FreeValue(c,params_from);JS_FreeValue(c,params_array);
}
#include "url_api.h"
#endif
