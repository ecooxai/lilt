/* The only inputs are synthetic sealed manifests; no provider identity,
 * stack or signed path is returned to the host. The ordinary browser and
 * both unmarked/flow comparison targets are not linked with this file. */
#define _GNU_SOURCE
#if !defined(LILT_BOOT_ORDER) || !defined(LILT_FLOW_TEST) || !defined(LILT_OFFLINE_SURFACE) || \
    defined(LILT_TEST_NETWORK) || defined(LILT_V8) || defined(LILT_V8_OBSERVER)
#error restricted lab only
#endif
#include "quickjs.h"
static JSValue boot_eval(JSContext *,const char *,size_t,const char *,int);
static void boot_close(JSContext *);
#define JS_Eval boot_eval
#define JS_FreeContext boot_close
#include "tests/isolated/realm.c"
#undef JS_Eval
#undef JS_FreeContext

extern void lilt_boot_boundary(JSContext *,unsigned,unsigned,unsigned,unsigned);
extern int lilt_boot_result(JSContext *,unsigned,unsigned,uint32_t,uint32_t *);
uint32_t boot_phase_words[5];
int boot_report_ok;
static JSValue boot_eval(JSContext *ctx,const char *src,size_t n,const char *file,int flags){
    unsigned i=trial_current_program;
    if(flags!=JS_EVAL_TYPE_GLOBAL||!trial_metrics||i>=page.scripts||
       src!=source_bytes+page.offsets[i]||n+1!=page.offsets[i+1]-page.offsets[i])
        return JS_ThrowTypeError(ctx,"Expected a known top-level program");
    const ProgramInfo *info=&program_info[i];
    unsigned type=info->kind==CLASSIC_SYNC?(*info->url?2:1):
                  info->kind==CLASSIC_ASYNC?3:info->kind==CLASSIC_DEFER?4:0;
    unsigned step=trial_metrics->attempted;
    lilt_boot_boundary(ctx,step,i+1,type,0);
    JSValue result=JS_Eval(ctx,src,n,file,flags);
    lilt_boot_boundary(ctx,step,i+1,type,1);
    return result;
}
static void boot_close(JSContext *ctx){
    boot_report_ok=lilt_boot_result(ctx,trial_metrics->attempted,trial_metrics->issue_index,
                                   trial_metrics->reports[0],boot_phase_words);
    JS_FreeContext(ctx);
}
