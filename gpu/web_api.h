#ifndef LILT_GPU_WEB_API_H
#define LILT_GPU_WEB_API_H
#ifdef LILT_LOCAL_WEBGPU
/* Single isolated, explicitly enabled synthetic realm. No driver or OS APIs.
 * All object authority is checked by identity against retained realm objects;
 * no "private" string property is trusted as a handle. */
#include "web_wire.h"
#include "profile.h"
#include "web_values.h"

typedef enum {
    LGW_GPU, LGW_ADAPTER, LGW_DEVICE, LGW_QUEUE, LGW_CONTEXT, LGW_TEXTURE,
    LGW_VIEW, LGW_SHADER, LGW_PIPELINE, LGW_BUFFER, LGW_ENCODER, LGW_PASS, LGW_COMMAND
} LgWebKind;

typedef struct LgWebSlot LgWebSlot;
struct LgWebSlot {
    JSValue object;
    LgWebKind kind;
    LgWebSlot *device, *context, *texture, *pass, *buffer, *pipeline;
    unsigned node;
    uint32_t width, height, size, count, offset, span;
    uint8_t *bytes;
    float clear[4];
    int dead, used, ended;
};

static struct {
    LgWebSlot slots[96];
    LgWebSlot *canvases[NODES];
    unsigned used, allocated;
    int busy;
    JSClassID array_buffer;
} lgw;

enum {
    LGW_CONTEXT_GET, LGW_ADAPTER_REQUEST, LGW_FORMAT, LGW_DEVICE_REQUEST,
    LGW_DESTROY, LGW_CONFIGURE, LGW_UNCONFIGURE, LGW_CURRENT,
    LGW_CREATE_VIEW, LGW_CREATE_SHADER, LGW_CREATE_PIPELINE, LGW_CREATE_BUFFER,
    LGW_WRITE, LGW_CREATE_ENCODER, LGW_BEGIN_PASS, LGW_SET_PIPELINE,
    LGW_SET_BUFFER, LGW_DRAW, LGW_END, LGW_FINISH, LGW_SUBMIT
};
typedef struct { LgWebKind kind; const char *name; int arity, op; } LgWebMethod;
static const LgWebMethod lgw_methods[]={
    {LGW_GPU,"requestAdapter",0,LGW_ADAPTER_REQUEST},
    {LGW_GPU,"getPreferredCanvasFormat",0,LGW_FORMAT},
    {LGW_ADAPTER,"requestDevice",0,LGW_DEVICE_REQUEST},
    {LGW_DEVICE,"destroy",0,LGW_DESTROY},
    {LGW_DEVICE,"createShaderModule",1,LGW_CREATE_SHADER},
    {LGW_DEVICE,"createRenderPipeline",1,LGW_CREATE_PIPELINE},
    {LGW_DEVICE,"createBuffer",1,LGW_CREATE_BUFFER},
    {LGW_DEVICE,"createCommandEncoder",0,LGW_CREATE_ENCODER},
    {LGW_QUEUE,"writeBuffer",3,LGW_WRITE},
    {LGW_QUEUE,"submit",1,LGW_SUBMIT},
    {LGW_CONTEXT,"configure",1,LGW_CONFIGURE},
    {LGW_CONTEXT,"unconfigure",0,LGW_UNCONFIGURE},
    {LGW_CONTEXT,"getCurrentTexture",0,LGW_CURRENT},
    {LGW_TEXTURE,"createView",0,LGW_CREATE_VIEW},
    {LGW_TEXTURE,"destroy",0,LGW_DESTROY},
    {LGW_BUFFER,"destroy",0,LGW_DESTROY},
    {LGW_ENCODER,"beginRenderPass",1,LGW_BEGIN_PASS},
    {LGW_ENCODER,"finish",0,LGW_FINISH},
    {LGW_PASS,"setPipeline",1,LGW_SET_PIPELINE},
    {LGW_PASS,"setVertexBuffer",2,LGW_SET_BUFFER},
    {LGW_PASS,"draw",1,LGW_DRAW},
    {LGW_PASS,"end",0,LGW_END}
};

static JSValue lgw_dispatch(JSContext *,JSValueConst,int,JSValueConst *,int);

static int lgw_prop(JSContext *c,JSValue obj,const char *key,JSValue v) {
    if (JS_IsException(v)) return 0;
    return JS_DefinePropertyValueStr(c,obj,key,v,JS_PROP_ENUMERABLE)>0;
}

static int lgw_method(JSContext *c,JSValue obj,const char *name,int arity,int op) {
    return lgw_prop(c,obj,name,JS_NewCFunctionMagic(c,lgw_dispatch,name,arity,
                                                    JS_CFUNC_generic_magic,op));
}

static LgWebSlot *lgw_new(JSContext *c,LgWebKind kind,LgWebSlot *device) {
    if (lgw.used>=sizeof lgw.slots/sizeof lgw.slots[0]) {
        JS_ThrowRangeError(c,"Local WebGPU object quota");
        return NULL;
    }
    JSValue o=JS_NewObjectProto(c,JS_NULL);
    if (JS_IsException(o)) return NULL;
    LgWebSlot *h=&lgw.slots[lgw.used++];
    h->object=o;
    h->kind=kind;
    h->device=kind==LGW_DEVICE ? h : device;
    for (size_t j=0;j<sizeof lgw_methods/sizeof lgw_methods[0];++j) {
        const LgWebMethod *m=&lgw_methods[j];
        if (m->kind==kind && !lgw_method(c,o,m->name,m->arity,m->op|((int)kind<<8))) return NULL;
    }
    return h;
}

static LgWebSlot *lgw_slot(JSValueConst value,LgWebKind kind) {
    if (JS_IsObject(value)) {
        for (unsigned i=0;i<lgw.used;++i) {
            LgWebSlot *h=&lgw.slots[i];
            if (h->kind==kind && JS_VALUE_GET_PTR(value)==JS_VALUE_GET_PTR(h->object))
                return h;
        }
    }
    return NULL;
}

static int lgw_active(const LgWebSlot *h) {
    return h && !h->dead && (!h->device || !h->device->dead);
}

static JSValue lgw_ref(JSContext *c,LgWebSlot *h) {
    return h ? JS_DupValue(c,h->object) : JS_EXCEPTION;
}

/* Read only the original wire node, never a page-supplied canvas.width
 * expando. Host independently checks these values against its own document. */
static int lgw_dimension(unsigned i,const char *name,uint32_t fallback,uint32_t *out) {
    for (unsigned j=0;j<EXTRA_ATTRS;++j) {
        const JAttr *a=&page.nodes[i].attrs[j];
        if (!a->present || strcmp(a->name,name)) continue;
        uint32_t n=0;
        for (const char *p=a->value;*p;++p) {
            if (*p<'0'||*p>'9') return 0;
            n=n*10u+(unsigned)(*p-'0');
            if (n>1024) return 0;
        }
        *out=n;
        return n!=0;
    }
    *out=fallback;
    return 1;
}

static int lgw_valid_canvas(unsigned i) {
    return i<page.count && page.nodes[i].index!=ORIGINAL_ROOT &&
           !strcmp(page.nodes[i].name,"canvas") && connected(i);
}

static int lgw_current(const LgWebSlot *tex) {
    if (!lgw_active(tex) || !tex->context || tex->context->texture!=tex) return 0;
    uint32_t w,h;
    return lgw_valid_canvas(tex->node) && tex->context->device==tex->device &&
           lgw_dimension(tex->node,"width",300,&w) && w==tex->width &&
           lgw_dimension(tex->node,"height",150,&h) && h==tex->height;
}

static int lgw_optional_empty(LgWebCall *s,int argc,JSValueConst *argv) {
    return !argc || (argc==1 && (JS_IsUndefined(argv[0]) || lgw_fields(s,argv[0],"")));
}

static int lgw_options(LgWebCall *s,JSValueConst o,int *force) {
    if (JS_IsUndefined(o)) return 1;
    if (!lgw_fields(s,o,"forceFallbackAdapter powerPreference")) return 0;
    JSValue f=lgw_get(s,o,"forceFallbackAdapter");
    JSValue p=lgw_get(s,o,"powerPreference");
    if (!JS_IsUndefined(f)) {
        if (!JS_IsBool(f)) return 0;
        *force=JS_ToBool(s->c,f);
    }
    return !s->bad && (JS_IsUndefined(p) || lgw_str(s->c,p,"high-performance") ||
                       lgw_str(s->c,p,"low-power"));
}

static int lgw_request(LgWebCall *s,JSValueConst o) {
    if (JS_IsUndefined(o)) return 1;
    if (!lgw_fields(s,o,"requiredFeatures requiredLimits defaultQueue")) return 0;
    JSValue features=lgw_get(s,o,"requiredFeatures");
    JSValue limits=lgw_get(s,o,"requiredLimits");
    JSValue queue=lgw_get(s,o,"defaultQueue");
    return !s->bad && (JS_IsUndefined(features) || lgw_array(s,features,0)) &&
           (JS_IsUndefined(limits)||lgw_fields(s,limits,"")) &&
           (JS_IsUndefined(queue)||lgw_fields(s,queue,""));
}

static int lgw_pipeline(LgWebCall *s,LgWebSlot *dev,JSValueConst desc) {
    JSContext *c=s->c;
    if (!lgw_fields(s,desc,"layout vertex fragment primitive") ||
        !lgw_str(c,lgw_get(s,desc,"layout"),"auto")) return 0;
    JSValue v=lgw_get(s,desc,"vertex"), f=lgw_get(s,desc,"fragment");
    JSValue p=lgw_get(s,desc,"primitive");
    if (!lgw_fields(s,v,"module entryPoint buffers") ||
        !lgw_fields(s,f,"module entryPoint targets") ||
        !lgw_opt_str(s,v,"entryPoint","vs") || !lgw_opt_str(s,f,"entryPoint","fs")) return 0;
    LgWebSlot *vs=lgw_slot(lgw_get(s,v,"module"),LGW_SHADER);
    LgWebSlot *fs=lgw_slot(lgw_get(s,f,"module"),LGW_SHADER);
    if (!vs || !fs || vs->device!=dev || fs->device!=dev) return 0;
    if (!JS_IsUndefined(p) && (!lgw_fields(s,p,"topology cullMode frontFace") ||
        !lgw_opt_str(s,p,"topology","triangle-list") ||
        !lgw_opt_str(s,p,"cullMode","none") || !lgw_opt_str(s,p,"frontFace","ccw"))) return 0;
    JSValue buffers=lgw_get(s,v,"buffers"), targets=lgw_get(s,f,"targets");
    if (!lgw_array(s,buffers,1) || !lgw_array(s,targets,1)) return 0;
    JSValue b=lgw_get(s,buffers,"0"), t=lgw_get(s,targets,"0");
    if (!lgw_fields(s,b,"arrayStride attributes stepMode") ||
        !lgw_is(c,lgw_get(s,b,"arrayStride"),24) ||
        !lgw_opt_str(s,b,"stepMode","vertex") || !lgw_fields(s,t,"format") ||
        !lgw_str(c,lgw_get(s,t,"format"),"rgba8unorm")) return 0;
    JSValue attrs=lgw_get(s,b,"attributes");
    if (!lgw_array(s,attrs,2)) return 0;
    for (unsigned i=0;i<2;++i) {
        JSValue a=lgw_get(s,attrs,i ? "1" : "0");
        if (!lgw_fields(s,a,"offset shaderLocation format") ||
            !lgw_is(c,lgw_get(s,a,"offset"),i ? 8 : 0) ||
            !lgw_is(c,lgw_get(s,a,"shaderLocation"),i) ||
            !lgw_str(c,lgw_get(s,a,"format"),i ? "float32x4" : "float32x2")) return 0;
    }
    return !s->bad;
}

static int lgw_upload(JSContext *c,LgWebSlot *b,uint32_t offset,int argc,JSValueConst *argv) {
    if (!JS_IsObject(argv[2]) || offset>b->size || offset%4) return 0;
    size_t ofs=0,n=0,step=1,size=0;
    uint32_t start=0,units=0;
    int has_len=argc==5 && !JS_IsUndefined(argv[4]);
    if (argc>=4 && !JS_IsUndefined(argv[3]) && !lgw_uint(c,argv[3],&start)) return 0;
    if (has_len && !lgw_uint(c,argv[4],&units)) return 0;
    int raw=JS_GetClassID(argv[2])==lgw.array_buffer;
    JSValue backing=raw ? JS_DupValue(c,argv[2]) :
                    codec_view(c,argv[2],&ofs,&n,&step);
    if (JS_IsException(backing)) return 0;
    uint8_t *bytes=JS_GetArrayBuffer(c,&size,backing);
    if (raw) n=size;
    int ok=bytes && JS_GetClassID(backing)==lgw.array_buffer &&
           step>0 && step<=8 && ofs<=size && n<=size-ofs && start<=n/step;
    if (ok) {
        size_t begin=(size_t)start*step;
        size_t len=has_len ? (size_t)units*step : n-begin;
        ok=len<=n-begin && len<=b->size-offset && len%4==0;
        if (ok && len) memcpy(b->bytes+offset,bytes+ofs+begin,len);
    }
    JS_FreeValue(c,backing);
    return ok;
}

static JSValue lgw_reject(JSContext *c,const char *why) {
    return JS_HasException(c) ? JS_EXCEPTION :
           JS_ThrowTypeError(c,"Restricted WebGPU: %s",why);
}

static JSValue lgw_prepare_pass(LgWebCall *s,LgWebSlot *enc,JSValueConst desc) {
    JSContext *c=s->c;
    if (enc->pass || enc->used || !lgw_fields(s,desc,"colorAttachments"))
        return lgw_reject(c,"one render pass per encoder");
    JSValue a=lgw_get(s,desc,"colorAttachments");
    if (!lgw_array(s,a,1)) return lgw_reject(c,"one attachment required");
    JSValue x=lgw_get(s,a,"0");
    float color[4];
    if (!lgw_fields(s,x,"view clearValue loadOp storeOp") ||
        !lgw_str(c,lgw_get(s,x,"loadOp"),"clear") ||
        !lgw_str(c,lgw_get(s,x,"storeOp"),"store") ||
        !lgw_color(s,lgw_get(s,x,"clearValue"),color))
        return lgw_reject(c,"require clear/store and premultiplied color");
    LgWebSlot *view=lgw_slot(lgw_get(s,x,"view"),LGW_VIEW);
    if (s->bad || !view || view->device!=enc->device || !lgw_current(view->texture))
        return lgw_reject(c,"wrong device or expired texture view");
    LgWebSlot *pass=lgw_new(c,LGW_PASS,enc->device);
    if (!pass) return JS_EXCEPTION;
    pass->texture=view->texture;
    memcpy(pass->clear,color,sizeof color);
    enc->pass=pass;
    return lgw_ref(c,pass);
}

static int lgw_vertices(LgWebSlot *p) {
    if (!p->count) return 1;
    if (!lgw_active(p->buffer) || !p->pipeline ||
        p->count>LG_MAX_VERTICES || p->count%3 ||
        p->offset>p->buffer->size || p->span>p->buffer->size-p->offset ||
        p->count>p->span/sizeof(LgVertex)) return 0;
    const uint8_t *data=p->buffer->bytes+p->offset;
    for (unsigned j=0;j<p->count;++j) {
        LgVertex v;
        memcpy(&v,data+sizeof v*j,sizeof v);
        if (!(v.x>=-1 && v.x<=1 && v.y>=-1 && v.y<=1 &&
              v.rgba[3]>=0 && v.rgba[3]<=1)) return 0;
        for (int k=0;k<3;++k)
            if (!(v.rgba[k]>=0 && v.rgba[k]<=v.rgba[3])) return 0;
    }
    return 1;
}

static JSValue lgw_submit(LgWebCall *s,LgWebSlot *queue,JSValueConst list) {
    JSContext *c=s->c;
    if (!lgw_array(s,list,1)) return lgw_reject(c,"one command buffer required");
    LgWebSlot *cmd=lgw_slot(lgw_get(s,list,"0"),LGW_COMMAND);
    if (s->bad || !cmd || cmd->device!=queue->device || cmd->used ||
        !cmd->pass || !cmd->pass->ended)
        return lgw_reject(c,"wrong, used, or incomplete command buffer");
    LgWebSlot *p=cmd->pass, *t=p->texture;
    if (!lgw_current(t) || !lgw_vertices(p))
        return lgw_reject(c,"expired texture or invalid vertex data");
    LgWebFrame *out=&page.web_output;
    if (out->frame || !page.web_generation || !page.web_mode)
        return lgw_reject(c,"only one submit per authorized document");
    /* Publication is atomic with respect to the worker loop. All reads and
     * validation happen first. No interpreter callback while copying. */
    out->generation=page.web_generation;
    out->node=t->node;
    out->width=t->width;
    out->height=t->height;
    out->count=p->count;
    memcpy(out->clear,p->clear,sizeof p->clear);
    if (p->count) memcpy(out->vertices,p->buffer->bytes+p->offset,p->count*sizeof(LgVertex));
    cmd->used=1;
    t->dead=1;
    t->context->texture=NULL;
    out->frame=1;
    return JS_UNDEFINED;
}

static JSValue lgw_run(LgWebCall *s,JSValueConst self,int argc,JSValueConst *argv,int magic) {
    JSContext *c=s->c;
    JSValueConst arg=argc ? argv[0] : JS_UNDEFINED;
    int op=magic&255;
    if (op==LGW_CONTEXT_GET) {
        int i=node_id(self);
        if (i<0 || !lgw_valid_canvas((unsigned)i))
            return lgw_reject(c,"expected an attached original canvas");
        if (!lgw_str(c,arg,"webgpu")) return JS_NULL;
        if (argc!=1) return lgw_reject(c,"unsupported canvas options");
        LgWebSlot *context=lgw.canvases[i];
        if (!context) {
            context=lgw_new(c,LGW_CONTEXT,NULL);
            if (!context || !lgw_prop(c,context->object,"canvas",JS_DupValue(c,self)))
                return JS_EXCEPTION;
            context->node=(unsigned)i;
            lgw.canvases[i]=context;
        }
        return lgw_ref(c,context);
    }
    LgWebSlot *h=lgw_slot(self,(LgWebKind)(magic>>8));
    if (!h) return lgw_reject(c,"invalid receiver");
    if (op==LGW_DESTROY && argc==0) {
        h->dead=1;
        if (h->kind==LGW_BUFFER && h->bytes) {
            js_free(c,h->bytes);
            h->bytes=NULL;
            lgw.allocated-=h->size;
        }
        return JS_UNDEFINED;
    }
    if (h->kind!=LGW_CONTEXT && !lgw_active(h))
        return lgw_reject(c,"object or device destroyed");
    switch (op) {
    case LGW_FORMAT:
        if (!argc) return JS_NewString(c,"rgba8unorm");
        break;
    case LGW_ADAPTER_REQUEST: {
        int force=0;
        if (argc>1 || !lgw_options(s,arg,&force)) break;
        if (!page.web_generation || (page.web_mode!=LG_HARDWARE && page.web_mode!=LG_SOFTWARE) ||
            (force && page.web_mode!=LG_SOFTWARE)) return JS_NULL;
        LgWebSlot *a=lgw_new(c,LGW_ADAPTER,NULL);
        if (!a || !lgw_prop(c,a->object,"isFallbackAdapter",
                            JS_NewBool(c,page.web_mode==LG_SOFTWARE))) return JS_EXCEPTION;
        return lgw_ref(c,a);
    }
    case LGW_DEVICE_REQUEST: {
        if (h->used || argc>1 || !lgw_request(s,arg)) break;
        LgWebSlot *dev=lgw_new(c,LGW_DEVICE,NULL);
        if (!dev) return JS_EXCEPTION;
        LgWebSlot *queue=lgw_new(c,LGW_QUEUE,dev);
        if (!queue || !lgw_prop(c,dev->object,"queue",lgw_ref(c,queue))) return JS_EXCEPTION;
        h->used=1;
        return lgw_ref(c,dev);
    }
    case LGW_CONFIGURE: {
        if (argc!=1 || !lgw_fields(s,arg,"device format alphaMode usage") ||
            !lgw_str(c,lgw_get(s,arg,"format"),"rgba8unorm") ||
            !lgw_str(c,lgw_get(s,arg,"alphaMode"),"premultiplied")) break;
        JSValue usage=lgw_get(s,arg,"usage");
        LgWebSlot *dev=lgw_slot(lgw_get(s,arg,"device"),LGW_DEVICE);
        uint32_t width,height;
        if (s->bad || (!JS_IsUndefined(usage) && !lgw_is(c,usage,16)) ||
            !lgw_active(dev) || !lgw_valid_canvas(h->node) ||
            !lgw_dimension(h->node,"width",300,&width) ||
            !lgw_dimension(h->node,"height",150,&height)) break;
        h->texture=NULL;
        h->width=width;
        h->height=height;
        h->device=dev;
        return JS_UNDEFINED;
    }
    case LGW_UNCONFIGURE:
        if (argc) break;
        h->texture=h->device=NULL;
        return JS_UNDEFINED;
    case LGW_CURRENT: {
        if (argc || !lgw_active(h->device) || !lgw_valid_canvas(h->node)) break;
        if (h->texture) {
            if (!lgw_current(h->texture)) break;
            return lgw_ref(c,h->texture);
        }
        LgWebSlot *tex=lgw_new(c,LGW_TEXTURE,h->device);
        if (!tex) return JS_EXCEPTION;
        tex->node=h->node;
        tex->width=h->width;
        tex->height=h->height;
        tex->context=h;
        if (!lgw_prop(c,tex->object,"width",JS_NewUint32(c,h->width)) ||
            !lgw_prop(c,tex->object,"height",JS_NewUint32(c,h->height)) ||
            !lgw_prop(c,tex->object,"format",JS_NewString(c,"rgba8unorm"))) return JS_EXCEPTION;
        h->texture=tex;
        return lgw_ref(c,tex);
    }
    case LGW_CREATE_VIEW: {
        if (!lgw_optional_empty(s,argc,argv) || !lgw_current(h)) break;
        LgWebSlot *view=lgw_new(c,LGW_VIEW,h->device);
        if (view) view->texture=h;
        return lgw_ref(c,view);
    }
    case LGW_CREATE_SHADER:
        if (argc!=1 || !lgw_fields(s,arg,"code") ||
            !lgw_str(c,lgw_get(s,arg,"code"),LG_VERTEX_WGSL))
            return lgw_reject(c,"only the exact local vertex WGSL profile is supported");
        return lgw_ref(c,lgw_new(c,LGW_SHADER,h));
    case LGW_CREATE_PIPELINE:
        if (argc!=1 || !lgw_pipeline(s,h,arg)) break;
        return lgw_ref(c,lgw_new(c,LGW_PIPELINE,h));
    case LGW_CREATE_BUFFER: {
        uint32_t size;
        if (argc!=1 || !lgw_fields(s,arg,"size usage mappedAtCreation") ||
            !lgw_uint(c,lgw_get(s,arg,"size"),&size) ||
            !size || size%4 || size>LG_MAX_VERTICES*sizeof(LgVertex) ||
            size>4*LG_MAX_VERTICES*sizeof(LgVertex)-lgw.allocated ||
            !lgw_is(c,lgw_get(s,arg,"usage"),40)) break;
        JSValue mapped=lgw_get(s,arg,"mappedAtCreation");
        if (s->bad || (!JS_IsUndefined(mapped) &&
            (!JS_IsBool(mapped)||JS_ToBool(c,mapped)))) break;
        LgWebSlot *b=lgw_new(c,LGW_BUFFER,h);
        if (!b || !lgw_prop(c,b->object,"size",JS_NewUint32(c,size)) ||
            !lgw_prop(c,b->object,"usage",JS_NewInt32(c,40))) return JS_EXCEPTION;
        b->bytes=js_mallocz(c,size);
        if (!b->bytes) return JS_EXCEPTION;
        b->size=size;
        lgw.allocated+=size;
        return lgw_ref(c,b);
    }
    case LGW_WRITE: {
        LgWebSlot *b=lgw_slot(arg,LGW_BUFFER);
        uint32_t offset;
        if (argc<3 || argc>5 || !lgw_active(b) || b->device!=h->device ||
            !lgw_uint(c,argv[1],&offset) || !lgw_upload(c,b,offset,argc,argv)) break;
        return JS_UNDEFINED;
    }
    case LGW_CREATE_ENCODER:
        if (!lgw_optional_empty(s,argc,argv)) break;
        return lgw_ref(c,lgw_new(c,LGW_ENCODER,h));
    case LGW_BEGIN_PASS:
        if (argc!=1) break;
        return lgw_prepare_pass(s,h,arg);
    case LGW_SET_PIPELINE: {
        LgWebSlot *pipeline=lgw_slot(arg,LGW_PIPELINE);
        if (argc!=1 || h->ended || h->count || !pipeline || pipeline->device!=h->device) break;
        h->pipeline=pipeline;
        return JS_UNDEFINED;
    }
    case LGW_SET_BUFFER: {
        uint32_t offset=0,span;
        if (argc<2 || argc>4 || h->ended || h->count || !lgw_is(c,arg,0)) break;
        LgWebSlot *b=lgw_slot(argv[1],LGW_BUFFER);
        if (!lgw_active(b) || b->device!=h->device ||
            (argc>=3 && !JS_IsUndefined(argv[2]) && !lgw_uint(c,argv[2],&offset)) ||
            offset>=b->size || offset%4) break;
        span=b->size-offset;
        if (argc==4 && !JS_IsUndefined(argv[3]) &&
            (!lgw_uint(c,argv[3],&span) || !span || span>b->size-offset)) break;
        h->buffer=b;
        h->offset=offset;
        h->span=span;
        return JS_UNDEFINED;
    }
    case LGW_DRAW: {
        uint32_t count;
        if (argc<1 || argc>4 || h->ended || h->count || !h->pipeline ||
            !lgw_active(h->buffer) || !lgw_uint(c,arg,&count) || !count ||
            count%3 || count>LG_MAX_VERTICES || count>h->span/sizeof(LgVertex)) break;
        for (int j=1;j<argc;++j)
            if (!JS_IsUndefined(argv[j]) && !lgw_is(c,argv[j],j==1 ? 1 : 0))
                return lgw_reject(c,"one uninstanced draw with zero first offsets required");
        h->count=count;
        return JS_UNDEFINED;
    }
    case LGW_END:
        if (argc || h->ended || !lgw_current(h->texture)) break;
        h->ended=1;
        return JS_UNDEFINED;
    case LGW_FINISH: {
        if (!lgw_optional_empty(s,argc,argv) || h->used || !h->pass || !h->pass->ended ||
            !lgw_current(h->pass->texture)) break;
        LgWebSlot *cmd=lgw_new(c,LGW_COMMAND,h->device);
        if (!cmd) return JS_EXCEPTION;
        cmd->pass=h->pass;
        h->used=1;
        return lgw_ref(c,cmd);
    }
    case LGW_SUBMIT:
        if (argc!=1) break;
        return lgw_submit(s,h,arg);
    }
    return lgw_reject(c,"unsupported descriptor, ownership, or encoder state");
}

static JSValue lgw_dispatch(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int magic) {
    if (lgw.busy) return lgw_reject(c,"nested native call");
    LgWebCall s={.c=c};
    lgw.busy=1;
    JSValue result=lgw_run(&s,self,argc,argv,magic);
    for (unsigned j=0;j<s.used;++j) JS_FreeValue(c,s.refs[j]);
    if (!JS_IsException(result) && (s.bad || JS_HasException(c))) {
        JS_FreeValue(c,result);
        result=lgw_reject(c,"invalid descriptor");
    }
    lgw.busy=0;
    int op=magic&255;
    if (op==LGW_ADAPTER_REQUEST || op==LGW_DEVICE_REQUEST)
        return lgw_async(c,result);
    return result;
}

static int lg_web_canvas(JSContext *c,JSValue o,unsigned i) {
    if (i>=page.count || strcmp(page.nodes[i].name,"canvas")) return -1;
    return lgw_method(c,o,"getContext",1,LGW_CONTEXT_GET) ? 0 : -1;
}

static int lg_web_begin(JSContext *c,JSValue global,JSValue navigator) {
    memset(&lgw,0,sizeof lgw);
    memset(&page.web_output,0,sizeof page.web_output);
    uint8_t byte=0;
    JSValue sample=JS_NewArrayBufferCopy(c,&byte,1);
    if (JS_IsException(sample)) return -1;
    lgw.array_buffer=JS_GetClassID(sample);
    JS_FreeValue(c,sample);
    LgWebSlot *gpu=lgw_new(c,LGW_GPU,NULL);
    if (!gpu || !lgw_prop(c,navigator,"gpu",lgw_ref(c,gpu))) return -1;
    JSValue usage=JS_NewObjectProto(c,JS_NULL);
    if (JS_IsException(usage)) return -1;
    if (!lgw_prop(c,usage,"VERTEX",JS_NewInt32(c,32)) ||
        !lgw_prop(c,usage,"COPY_DST",JS_NewInt32(c,8))) {
        JS_FreeValue(c,usage);
        return -1;
    }
    if (!lgw_prop(c,global,"GPUBufferUsage",usage)) return -1;
    JSValue texture=JS_NewObjectProto(c,JS_NULL);
    if (JS_IsException(texture)) return -1;
    if (!lgw_prop(c,texture,"RENDER_ATTACHMENT",JS_NewInt32(c,16))) {
        JS_FreeValue(c,texture);
        return -1;
    }
    return lgw_prop(c,global,"GPUTextureUsage",texture) ? 0 : -1;
}

static void lg_web_end(JSContext *c) {
    for (unsigned i=0;i<lgw.used;++i) {
        LgWebSlot *h=&lgw.slots[i];
        if (h->bytes) js_free(c,h->bytes);
        JS_FreeValue(c,h->object);
    }
    memset(&lgw,0,sizeof lgw);
    /* page.web_output is main's immutable pending frame after script exit. */
}
#endif
#endif
