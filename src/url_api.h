#ifndef LILT_URL_API_H
#define LILT_URL_API_H
#include "url_core.h"

/* Non-navigating URL values. HTTP(S) resolution delegates to the exact same
 * C routine used by links and the address bar. Neither constructing nor
 * changing an object sends a request, changes the document, or opens a file. */
typedef struct {
    JSValue params;
    char *main,*query,*hash;
    int special;
} WebAddress;
static JSClassID url_class;
static JSValue url_ctor,params_ctor;
static void url_free(JSRuntime *rt,JSValue self){
    WebAddress *u=JS_GetOpaque(self,url_class);
    if(!u)return;
    js_free_rt(rt,u->main);js_free_rt(rt,u->query);js_free_rt(rt,u->hash);
    JS_FreeValueRT(rt,u->params);js_free_rt(rt,u);
}
static void url_mark(JSRuntime *rt,JSValueConst self,JS_MarkFunc *mark){
    WebAddress *u=JS_GetOpaque(self,url_class);
    if(u)JS_MarkValue(rt,u->params,mark);
}
static char *url_copy(JSContext *c,const char *s,size_t n){
    char *out=js_malloc(c,n+1);if(out){memcpy(out,s,n);out[n]=0;}return out;
}
static char *url_escape(JSContext *c,const char *s,size_t n,int part,int special){
    static const char hex[]="0123456789ABCDEF";
    if(n>QUERY_LIMIT){JS_ThrowRangeError(c,"URL too long");return NULL;}
    char *r=js_malloc(c,n*3+1);if(!r)return NULL;
    size_t at=0;
    for(size_t i=0;i<n;i++){
        unsigned b=(unsigned char)s[i];
        if(b=='\t'||b=='\r'||b=='\n')continue;
        int quote=b<0x20||b>0x7e;
        if(part!=':')quote|=b==0x20||b=='"'||b=='<'||b=='>';
        if(part=='?')quote|=b=='#'||(special&&b=='\'');
        if(part=='#')quote|=b=='\x60';
        if(part=='/')quote|=b=='#'||b=='?'||b=='\x60'||b=='{'||b=='}'||b=='^';
        if(quote){r[at++]='%';r[at++]=hex[b>>4];r[at++]=hex[b&15];}
        else r[at++]=(char)b;
    }
    r[at]=0;return r;
}
static int query_notify(JSContext *c,Query *q){
    if(JS_IsUndefined(q->owner))return 0;
    WebAddress *u=JS_GetOpaque2(c,q->owner,url_class);if(!u)return -1;
    char *next=NULL;
    if(q->count){
        JSValue s=query_format(c,q);if(JS_IsException(s))return -1;
        size_t n=0;const char *v=JS_ToCStringLen(c,&n,s);
        if(v){next=url_copy(c,v,n);JS_FreeCString(c,v);}
        JS_FreeValue(c,s);if(!next)return -1;
    }
    js_free(c,u->query);u->query=next;return 0;
}
static void query_clear(JSContext *c,Query *q){
    for(unsigned i=0;i<q->count;i++)query_dispose(JS_GetRuntime(c),q->items[i]);
    js_free(c,q->items);q->items=NULL;q->count=q->capacity=0;q->bytes=0;
}
static int url_change_search(JSContext *c,WebAddress *u,const char *next,size_t n,int present,int special){
    Query *q=JS_GetOpaque2(c,u->params,params_class);if(!q)return -1;
    Query fresh={.owner=q->owner};
    char *new_text=NULL;
    if(present){
        new_text=url_escape(c,next,n,'?',special);if(!new_text)return -1;
        QueryText r={new_text,strlen(new_text)};
        if(query_parse_raw(c,&fresh,r,0)){
            js_free(c,new_text);query_clear(c,&fresh);return -1;
        }
    }
    query_clear(c,q);*q=fresh;
    js_free(c,u->query);u->query=new_text;return 0;
}
static char *url_to_string(JSContext *c,WebAddress *u,int with_ref){
    size_t pre=strlen(u->main);
    size_t suffix=(u->query?1+strlen(u->query):0)+(with_ref&&u->hash?1+strlen(u->hash):0);
    char *v=js_malloc(c,pre+suffix+1);if(!v)return NULL;
    memcpy(v,u->main,pre+1);
    if(u->query){strcat(v,"?");strcat(v,u->query);}
    if(with_ref&&u->hash){strcat(v,"#");strcat(v,u->hash);}
    return v;
}
static char *url_sanitize(JSContext *c,JSValueConst obj){
    QueryText s={0};if(query_text(c,&s,obj))return NULL;
    char *p=s.p,*end=p+s.n;
    while(p<end&&(unsigned char)*p<=32)p++;
    while(end>p&&(unsigned char)end[-1]<=32)end--;
    char *out=url_escape(c,p,(size_t)(end-p),':',0);
    js_free(c,s.p);return out;
}
/* Returns 1 on success, 0 on an unsupported address, and -1 on exception. */
static int url_assign(JSContext *c,WebAddress *u,const char *s,const char *base){
    if(strlen(s)>LILT_MAX_URI||(base&&strlen(base)>LILT_MAX_URI))return 0;
    char *resolved=NULL,*owned=NULL;
    gboolean special=FALSE;
    char *scheme=g_uri_parse_scheme(s);
    if(web(s)||(!scheme&&base&&web(base))){
        resolved=resolve_url(base,s);
        if(resolved&&!web(resolved)){g_free(resolved);resolved=NULL;}
        special=TRUE;
    }else if(local(s)||(!scheme&&base&&local(base))){
        resolved=resolve_url(local(s)?NULL:base,s);
        if(resolved&&!local(resolved)){g_free(resolved);resolved=NULL;}
    }else if(scheme&&g_ascii_strcasecmp(scheme,"http")&&g_ascii_strcasecmp(scheme,"https")){
        /* Other schemes have data-only opaque values. No use in networking. */
        char *lower=g_ascii_strdown(scheme,-1);
        resolved=g_strconcat(lower,s+strlen(scheme),NULL);g_free(lower);
    }
    g_free(scheme);
    if(!resolved)return 0;
    const char *end=resolved+strlen(resolved),*hash=strchr(resolved,'#');
    const char *qend=hash?hash:end,*query=memchr(resolved,'?',(size_t)(qend-resolved));
    const char *mend=query?query:qend;
    owned=url_copy(c,resolved,(size_t)(mend-resolved));
    if(!owned){g_free(resolved);return -1;}
    if(!special&&mend>resolved&&mend[-1]==' '){
        size_t n=(size_t)(mend-resolved);
        char *encoded=js_realloc(c,owned,n+3);
        if(!encoded){js_free(c,owned);g_free(resolved);return -1;}
        owned=encoded;memcpy(owned+n-1,"%20",4);
    }
    char *frag=hash?url_escape(c,hash+1,(size_t)(end-hash-1),'#',special):NULL;
    if((hash&&!frag)||url_change_search(c,u,query?query+1:"",query?(size_t)(qend-query-1):0,query!=NULL,special)){
        js_free(c,owned);js_free(c,frag);g_free(resolved);return -1;
    }
    js_free(c,u->hash);js_free(c,u->main);
    u->main=owned;u->hash=frag;u->special=special;
    g_free(resolved);return 1;
}
static JSValue url_new(JSContext *c,JSValueConst target,int argc,JSValueConst *argv,int mode){
    if(!argc)return JS_ThrowTypeError(c,"URL requires an input");
    char *s=url_sanitize(c,argv[0]);if(!s)return JS_EXCEPTION;
    char *base=NULL;
    if(argc>1&&!JS_IsUndefined(argv[1])){
        char *input=url_sanitize(c,argv[1]);
        if(!input){js_free(c,s);return JS_EXCEPTION;}
        if(web(input))base=resolve_url(NULL,input);
        else if(g_uri_peek_scheme(input))base=g_strdup(input);
        js_free(c,input);
        if(!base){js_free(c,s);return mode==1?JS_FALSE:mode==2?JS_NULL:JS_ThrowTypeError(c,"Invalid base URL");}
    }
    JSValue proto=JS_GetPropertyStr(c,mode?url_ctor:target,"prototype");
    JSValue self=JS_IsException(proto)?JS_EXCEPTION:JS_NewObjectProtoClass(c,proto,url_class);
    JS_FreeValue(c,proto);
    if(JS_IsException(self)){js_free(c,s);g_free(base);return self;}
    WebAddress *u=js_mallocz(c,sizeof *u);
    if(!u){js_free(c,s);g_free(base);JS_FreeValue(c,self);return JS_EXCEPTION;}
    JS_SetOpaque(self,u);u->params=JS_CallConstructor(c,params_ctor,0,NULL);
    int rc=JS_IsException(u->params)?-1:url_assign(c,u,s,base);
    js_free(c,s);g_free(base);
    if(rc<=0||mode==1){
        JS_FreeValue(c,self);
        if(rc<0)return JS_EXCEPTION;
        if(mode==1)return JS_NewBool(c,rc);
        return mode==2?JS_NULL:JS_ThrowTypeError(c,"Invalid URL");
    }
    Query *q=JS_GetOpaque2(c,u->params,params_class);
    if(!q){JS_FreeValue(c,self);return JS_EXCEPTION;}
    q->owner=JS_DupValue(c,self);return self;
}
enum {URL_HREF=1,URL_ORIGIN,URL_PROTOCOL,URL_HOST,URL_HOSTNAME,URL_PORT,URL_PATH,
      URL_SEARCH,URL_HASH,URL_PARAMS,URL_USER,URL_PASSWORD};
static JSValue url_property(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    WebAddress *u=JS_GetOpaque2(c,self,url_class);if(!u)return JS_EXCEPTION;
    if(mode<0){
        if(!argc)return JS_ThrowTypeError(c,"Missing URL component");
        if(mode==-URL_HREF){
            char *v=url_sanitize(c,argv[0]);if(!v)return JS_EXCEPTION;
            int rc=url_assign(c,u,v,NULL);js_free(c,v);
            return rc>0?JS_UNDEFINED:rc<0?JS_EXCEPTION:JS_ThrowTypeError(c,"Invalid URL");
        }
        QueryText in={0};if(query_text(c,&in,argv[0]))return JS_EXCEPTION;
        int rc=0;
        if(mode==-URL_SEARCH){
            size_t drop=in.n&&in.p[0]=='?';
            rc=url_change_search(c,u,in.p+drop,in.n-drop,!!in.n,u->special);
        }else if(mode==-URL_HASH){
            size_t drop=in.n&&in.p[0]=='#';
            char *next=in.n?url_escape(c,in.p+drop,in.n-drop,'#',0):NULL;
            if(in.n&&!next)rc=-1;
            else{js_free(c,u->hash);u->hash=next;}
        }else if(mode==-URL_PATH&&u->special){
            char *v=url_escape(c,in.p,in.n,'/',1);
            if(!v)rc=-1;
            else{
                const char *tail=uri_tail(u->main);
                char *base=g_strndup(u->main,(gsize)(tail-u->main));
                char *joined=g_strconcat(base,*v=='/'?"":"/",v,NULL);
                char *norm=resolve_url(NULL,joined);
                if(norm){
                    char *next=url_copy(c,norm,strlen(norm));
                    if(!next)rc=-1;
                    else{js_free(c,u->main);u->main=next;}
                }
                g_free(norm);g_free(joined);g_free(base);js_free(c,v);
            }
        }
        js_free(c,in.p);return rc?JS_EXCEPTION:JS_UNDEFINED;
    }
    const char *colon=strchr(u->main,':'),*path=(u->special||local(u->main))?uri_tail(u->main):colon+1;
    if(mode==URL_HREF){
        char *v=url_to_string(c,u,1);if(!v)return JS_EXCEPTION;
        JSValue r=JS_NewString(c,v);js_free(c,v);return r;
    }
    if(mode==URL_PROTOCOL)return JS_NewStringLen(c,u->main,(size_t)(colon-u->main+1));
    if(mode==URL_PATH)return JS_NewString(c,path);
    if(mode==URL_ORIGIN)return u->special?JS_NewStringLen(c,u->main,(size_t)(path-u->main)):JS_NewString(c,"null");
    if(mode==URL_SEARCH||mode==URL_HASH){
        const char *raw=mode==URL_SEARCH?u->query:u->hash;
        if(!raw||!*raw)return JS_NewString(c,"");
        char *out=g_strconcat(mode==URL_SEARCH?"?":"#",raw,NULL);
        JSValue v=JS_NewString(c,out);g_free(out);return v;
    }
    if(mode==URL_PARAMS)return JS_DupValue(c,u->params);
    if(u->special&&(mode==URL_HOST||mode==URL_HOSTNAME||mode==URL_PORT)){
        const char *start=colon+3,*p=start;
        if(*p=='['){const char *bracket=strchr(p,']');if(bracket)p=bracket+1;}
        const char *port=memchr(p,':',(size_t)(path-p));
        if(mode==URL_PORT)return port?JS_NewStringLen(c,port+1,(size_t)(path-port-1)):JS_NewString(c,"");
        const char *stop=mode==URL_HOSTNAME&&port?port:path;
        return JS_NewStringLen(c,start,(size_t)(stop-start));
    }
    return JS_NewString(c,"");
}
static int urls_begin(JSContext *c,JSValueConst global){
    const JSClassDef def={.class_name="URL",.finalizer=url_free,.gc_mark=url_mark};
    JS_NewClassID(&url_class);if(JS_NewClass(JS_GetRuntime(c),url_class,&def))return -1;
    params_ctor=JS_GetPropertyStr(c,global,"URLSearchParams");
    url_ctor=JS_NewCFunctionMagic(c,url_new,"URL",1,JS_CFUNC_constructor_magic,0);
    JSValue p=JS_NewObject(c);JS_SetClassProto(c,url_class,JS_DupValue(c,p));
    if(JS_IsException(url_ctor)||JS_SetConstructor(c,url_ctor,p)<0){JS_FreeValue(c,p);return -1;}
    const char *keys[]={"","href","origin","protocol","host","hostname","port","pathname",
                        "search","hash","searchParams","username","password"};
    for(int i=1;i<=URL_PASSWORD;i++){
        JSAtom atom=JS_NewAtom(c,keys[i]);
        int set=i==URL_HREF||i==URL_SEARCH||i==URL_HASH||i==URL_PATH;
        JS_DefinePropertyGetSet(c,p,atom,JS_NewCFunctionMagic(c,url_property,"get",0,JS_CFUNC_generic_magic,i),
            set?JS_NewCFunctionMagic(c,url_property,"set",1,JS_CFUNC_generic_magic,-i):JS_UNDEFINED,
            JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
        JS_FreeAtom(c,atom);
    }
    method(c,url_ctor,"canParse",url_new,1,1);method(c,url_ctor,"parse",url_new,1,2);
    method(c,p,"toJSON",url_property,0,URL_HREF);method(c,p,"toString",url_property,0,URL_HREF);
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),label=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,label);
    JS_DefinePropertyValue(c,p,key,JS_NewString(c,"URL"),JS_PROP_CONFIGURABLE);
    JS_FreeAtom(c,key);JS_FreeValue(c,label);JS_FreeValue(c,sym);JS_FreeValue(c,p);
    return JS_SetPropertyStr(c,global,"URL",JS_DupValue(c,url_ctor))<0?-1:0;
}
static void urls_end(JSContext *c){
    JS_FreeValue(c,url_ctor);JS_FreeValue(c,params_ctor);
}
#endif
