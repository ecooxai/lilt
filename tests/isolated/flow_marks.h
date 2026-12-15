/* Only for the private fixture interpreter. JSValue layout, payload,
 * semantics and reference ownership are unchanged. No getter, exception
 * formatter, string conversion or additional object lookup is performed.
 * Labels stay alongside a bounded set of live bytecode frames; no
 * pointer or content from a frame is returned to the host.
 *
 * This is a trace of supported transitions, not a JS dataflow analyzer.
 * Dropped operations, objects, detached cells and unmodelled aliases can
 * only be reported coarsely. Never use this for an authorization decision. */
#ifndef LILT_TEST_FLOW_COPY
#error private interpreter copy only
#endif
#define LILT_TEST_OPERAND_COPY 1
#include "operand_kinds.h"
extern void lilt_flow_record(unsigned code);
static const char *const flow_interfaces[]={
#include "interfaces.inc"
};
_Static_assert(sizeof flow_interfaces/sizeof *flow_interfaces==216,"fixed vocabulary");
enum {
    F_WINDOW=217, F_ABSENT, F_DATA, F_SLOW, F_LITERAL, F_UNKNOWN,
    F_OMITTED, F_DETACHED, F_INDEXED, F_RESULT, F_GLOBAL, F_ESCAPE,
    F_IDX_WINDOW, F_IDX_WINDOW_DATA, F_IDX_MISS, F_IDX_INTEGER,
    F_IDX_ARRAY, F_IDX_SLOT, F_IDX_VALUE, F_IDX_ACCESS, F_IDX_OTHER,
    F_IDX_PRIMITIVE, F_IDX_TYPED, F_IDX_SYMBOL,
    F_DEPTH=48, F_VARIABLES=192, F_ARGUMENTS=32
};
typedef struct LiltMark {
    const JSStackFrame *frame;   /* usable only until the function exits */
    const JSValue *sending;      /* direct JS call window only */
    struct LiltMark *caller;
    uint16_t vars,args;
    uint8_t arg[F_ARGUMENTS],local[F_VARIABLES];
    uint8_t blocked,mapped,pass,returned;
} LiltMark;
static LiltMark flow_live[F_DEPTH];
static size_t flow_depth;

#ifdef LILT_BOOT_ORDER
#include "boot_marks.h"
#endif
static unsigned flow_missing(JSContext *ctx, JSValueConst receiver, JSAtom prop){
    if(JS_VALUE_GET_TAG(receiver)!=JS_TAG_OBJECT ||
       JS_VALUE_GET_OBJ(receiver)!=JS_VALUE_GET_OBJ(ctx->global_obj))
        return F_ABSENT;
#ifdef LILT_BOOT_ORDER
    /* All small positive labels are now private slots. A named read
     * must never be interpreted as an indexed identity. */
    (void)prop;
    return F_WINDOW;
#else
    if(prop==JS_ATOM_NULL||__JS_AtomIsTaggedInt(prop))return F_WINDOW;
    const JSAtomStruct *a=ctx->rt->atom_array[prop];
    if(a->atom_type!=JS_ATOM_TYPE_STRING||a->is_wide_char||
       !a->len||a->len>32||a->u.str8[0]<'A'||a->u.str8[0]>'Z')return F_WINDOW;
    for(size_t i=0;i<sizeof flow_interfaces/sizeof *flow_interfaces;i++)
        if(a->len==strlen(flow_interfaces[i])&&!memcmp(a->u.str8,flow_interfaces[i],a->len))
            return (unsigned)i+1;
    return F_WINDOW;
#endif
}
/* Invoked only at an already-resolved empty result on the original
 * property chain. prop is borrowed from the VM before JS_FreeAtom().
 * Identity, not a name, distinguishes the realm global. No second ToKey,
 * proxy trap or getter is performed. Absent standard interface names
 * share the predeclared 1..216 disposition with named reads. */
_Static_assert(F_IDX_SYMBOL==240,"bounded dispositions");
static unsigned flow_index_absent(JSContext *ctx, JSValueConst obj, JSAtom prop){
    if(JS_VALUE_GET_TAG(obj)!=JS_TAG_OBJECT)return F_IDX_PRIMITIVE;
    JSObject *owner=JS_VALUE_GET_OBJ(obj);
    int integer=__JS_AtomIsTaggedInt(prop);
    if(!integer&&ctx->rt->atom_array[prop]->atom_type!=JS_ATOM_TYPE_STRING)
        return F_IDX_SYMBOL;
    if(owner==JS_VALUE_GET_OBJ(ctx->global_obj)){
#ifdef LILT_BOOT_ORDER
        return boot_miss(ctx,prop);
#else
        unsigned name=flow_missing(ctx,obj,prop);
        return name==F_WINDOW?F_IDX_WINDOW:name;
#endif
    }
    if(owner->class_id==JS_CLASS_ARRAY)return F_IDX_ARRAY;
    if(owner->class_id!=JS_CLASS_OBJECT)return F_IDX_OTHER;
    return integer?F_IDX_INTEGER:F_IDX_MISS;
}
static unsigned flow_index_data(JSContext *ctx,JSValueConst obj){
    return JS_VALUE_GET_TAG(obj)==JS_TAG_OBJECT&&
           JS_VALUE_GET_OBJ(obj)==JS_VALUE_GET_OBJ(ctx->global_obj)?
           F_IDX_WINDOW_DATA:F_IDX_VALUE;
}
static LiltMark *flow_enter(JSStackFrame *frame,int vars,int actual,JSValue *argv){
    if(flow_depth>=F_DEPTH)return NULL;
    LiltMark *m=&flow_live[flow_depth++];
    m->frame=frame;
    m->vars=vars<F_VARIABLES?vars:F_VARIABLES;
    m->args=frame->arg_count<F_ARGUMENTS?frame->arg_count:F_ARGUMENTS;
    for(int i=actual;i<m->args;i++)m->arg[i]=F_OMITTED;
    if(flow_depth>=2){
        LiltMark *p=m-1;
        if(p->frame==frame->prev_frame&&p->sending&&p->sending==argv){
            m->caller=p;
            if(actual>0&&actual<=m->args)m->arg[actual-1]=p->pass;
            p->sending=NULL;
        }
    }
    return m;
}
static void flow_leave(LiltMark *m){
    if(!m)return;
    memset(m,0,sizeof *m);
    --flow_depth;
}
static void flow_escape(void){
    /* An indirect reference may no longer be bound to the direct store
     * hooks. Refuse to attribute any variable from these live frames. */
    for(size_t i=0;i<flow_depth;i++)flow_live[i].blocked=1;
}
static unsigned flow_get(LiltMark *m,int args,unsigned i){
    if(!m)return 0;
    if(m->blocked||(args&&m->mapped))return F_ESCAPE;
    if(args)return !m->mapped&&i<m->args?m->arg[i]:0;
    return i<m->vars?m->local[i]:0;
}
static void flow_put(LiltMark *m,int args,unsigned i,unsigned src){
    if(!m||m->blocked)return;
    if(args){if(!m->mapped&&i<m->args)m->arg[i]=src;}
    else if(i<m->vars)m->local[i]=src;
}
static unsigned flow_ref(JSValue *slot,int write,unsigned src){
    /* Compare addresses of still-live frame slots only. Never read the
     * cell. A detached closure is not approximated using a stale label. */
    uintptr_t v=(uintptr_t)slot;
    for(size_t i=flow_depth;i--;){
        LiltMark *m=&flow_live[i];
        for(int a=0;a<2;a++){
            uintptr_t p=(uintptr_t)(a?m->frame->arg_buf:m->frame->var_buf);
            size_t n=a?m->args:m->vars;
            if(v<p||v-p>=n*sizeof *slot||(v-p)%sizeof *slot)continue;
            unsigned cell=(unsigned)((v-p)/sizeof *slot);
            if(write)flow_put(m,a,cell,src);
            return flow_get(m,a,cell);
        }
    }
    return F_DETACHED;
}
static unsigned flow_operand(unsigned op){
    switch(op){
    case OP_set_loc:case OP_set_loc_check:
#if SHORT_OPCODES
    case OP_set_loc0:case OP_set_loc1:case OP_set_loc2:case OP_set_loc3:case OP_set_loc8:
#endif
        return 10; /* a store which also produces its own result */
    default:return lilt_prev_class(op);
    }
}
static unsigned flow_default(unsigned op){
    switch(lilt_prev_class(op)){
    case 4:return F_GLOBAL;
    case 6:return F_INDEXED;
    case 7:return F_RESULT;
    case 8:return F_LITERAL;
    default:return F_UNKNOWN;
    }
}
static void flow_call(LiltMark *m,JSValue *args,int n,unsigned src){
    if(!m)return;
    m->sending=args;m->returned=0;
    m->pass=(n&&JS_IsUndefined(args[n-1]))?src:0;
}
static unsigned flow_after(LiltMark *m,JSValueConst result){
    if(!m)return 0;
    m->sending=NULL;
    return JS_IsUndefined(result)?m->returned:0;
}
static void flow_return(LiltMark *m,unsigned src){
    if(m&&m->caller)m->caller->returned=src;
}
