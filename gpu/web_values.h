#ifndef LILT_GPU_WEB_VALUES_H
#define LILT_GPU_WEB_VALUES_H
/* Include only in the test QuickJS realm. Descriptors are bounded records of
 * own data properties: no implicit coercions, accessors, or ignored extras. */
typedef struct {
    JSContext *c;
    JSValue refs[64];
    unsigned used;
    int bad;
} LgWebCall;

static JSValue lgw_get(LgWebCall *s,JSValueConst o,const char *key) {
    if (s->bad || s->used==64 || !JS_IsObject(o)) goto fail;
    JSAtom atom=JS_NewAtom(s->c,key);
    if (atom==JS_ATOM_NULL) goto fail;
    JSPropertyDescriptor d={0};
    int rc=JS_GetOwnProperty(s->c,&d,o,atom);
    JS_FreeAtom(s->c,atom);
    if (rc<0) goto fail;
    if (!rc) return JS_UNDEFINED;
    JS_FreeValue(s->c,d.getter);
    JS_FreeValue(s->c,d.setter);
    if (d.flags & JS_PROP_GETSET) {
        JS_FreeValue(s->c,d.value);
        goto fail;
    }
    s->refs[s->used++]=d.value;
    return d.value;
fail:
    s->bad=1;
    return JS_UNDEFINED;
}

static int lgw_str(JSContext *c,JSValueConst v,const char *expected) {
    if (!JS_IsString(v)) return 0;
    size_t len=0;
    const char *p=JS_ToCStringLen(c,&len,v);
    if (!p) return 0;
    int ok=len==strlen(expected) && !memcmp(p,expected,len);
    JS_FreeCString(c,p);
    return ok;
}

static int lgw_key(const char *keys,const char *p,size_t n) {
    while (*keys) {
        size_t k=strcspn(keys," ");
        if (k==n && !memcmp(p,keys,k)) return 1;
        keys+=k;
        if (*keys) ++keys;
    }
    return 0;
}

static int lgw_fields(LgWebCall *s,JSValueConst o,const char *names) {
    if (s->bad || !JS_IsObject(o) || JS_IsFunction(s->c,o) ||
        JS_IsArray(s->c,o)!=0) return 0;
    JSPropertyEnum *keys=NULL;
    uint32_t n=0;
    if (JS_GetOwnPropertyNames(s->c,&keys,&n,o,JS_GPN_STRING_MASK|JS_GPN_SYMBOL_MASK)<0)
        return 0;
    int ok=n<=12;
    for (uint32_t i=0;i<n && ok;++i) {
        size_t len=0;
        const char *p=JS_AtomToCStringLen(s->c,&len,keys[i].atom);
        ok=p && lgw_key(names,p,len);
        if (p) JS_FreeCString(s->c,p);
    }
    JS_FreePropertyEnum(s->c,keys,n);
    return ok;
}

static int lgw_uint(JSContext *c,JSValueConst v,uint32_t *out) {
    double d;
    if (!JS_IsNumber(v) || JS_ToFloat64(c,&d,v)<0 ||
        !(d>=0 && d<=UINT32_MAX) || (uint32_t)d!=d) return 0;
    *out=(uint32_t)d;
    return 1;
}

static int lgw_is(JSContext *c,JSValueConst v,uint32_t n) {
    uint32_t k;
    return lgw_uint(c,v,&k) && k==n;
}

static int lgw_array(LgWebCall *s,JSValueConst v,uint32_t n) {
    return JS_IsArray(s->c,v)==1 && lgw_is(s->c,lgw_get(s,v,"length"),n);
}
static int lgw_opt_str(LgWebCall *s,JSValueConst v,const char *key,const char *value) {
    JSValue x=lgw_get(s,v,key);
    return !s->bad && (JS_IsUndefined(x) || lgw_str(s->c,x,value));
}

static int lgw_color(LgWebCall *s,JSValueConst v,float out[4]) {
    if (JS_IsUndefined(v)) { memset(out,0,4*sizeof *out); return 1; }
    int array=lgw_array(s,v,4);
    if (!array && !lgw_fields(s,v,"r g b a")) return 0;
    const char *keys[]={"r","g","b","a","0","1","2","3"};
    double channels[4];
    for (int i=0;i<4;++i) {
        JSValue val=lgw_get(s,v,keys[i+(array?4:0)]);
        double x;
        if (!JS_IsNumber(val) || JS_ToFloat64(s->c,&x,val)<0 || !(x>=0 && x<=1))
            return 0;
        channels[i]=x;
        out[i]=(float)x;
    }
    return channels[0]<=channels[3] && channels[1]<=channels[3] && channels[2]<=channels[3];
}

static JSValue lgw_async(JSContext *c,JSValue value) {
    int rejected=JS_IsException(value);
    if (rejected) value=JS_GetException(c);
    JSValue funcs[2];
    JSValue p=JS_NewPromiseCapability(c,funcs);
    if (!JS_IsException(p)) {
        JSValue ret=JS_Call(c,funcs[rejected],JS_UNDEFINED,1,&value);
        JS_FreeValue(c,funcs[0]);
        JS_FreeValue(c,funcs[1]);
        if (JS_IsException(ret)) { JS_FreeValue(c,p); p=JS_EXCEPTION; }
        else JS_FreeValue(c,ret);
    }
    JS_FreeValue(c,value);
    return p;
}
#endif
