/* Same QuickJS entry function and result. Record only the original parser
 * slot and ordinal of the first synchronous throw from an admitted script.
 * No JS objects, names, text, payload or address leave the guest. */
#define _GNU_SOURCE
#define LILT_PRIVATE_SINGLE_ARM 1
#include "quickjs.h"
#include "scope.h"
extern Result state;
static JSValue slot_eval(JSContext *,const char *,size_t,const char *,int);
#define JS_Eval slot_eval
#include "../realm.c"
#undef JS_Eval
static JSValue slot_eval(JSContext *c,const char *src,size_t bytes,const char *file,int flags){
    JSValue result=JS_Eval(c,src,bytes,file,flags);
    if(JS_IsException(result)&&!state.first_throw&&flags==JS_EVAL_TYPE_GLOBAL&&source_bytes){
        for(unsigned i=0;i<page.scripts;i++){
            if(src==source_bytes+page.offsets[i]&&bytes+1==page.offsets[i+1]-page.offsets[i]){
                state.first_throw=i+1;
                state.first_turn=trial_metrics->attempted;
                break;
            }
        }
    }
    return result;
}
