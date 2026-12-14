/* A disconnected synthetic script adapter. This is neither a public observer
 * nor a packaged worker. The fixture-only Fetch API writes to in-process
 * validation; this translation unit has no socket API, filesystem or GPU. */
#define _GNU_SOURCE
#if !defined(LILT_ISOLATED_ENTRY) || !defined(LILT_TEST_NETWORK) || defined(LILT_V8) || defined(LILT_LOCAL_WEBGPU) || defined(LILT_ENTRY_FRAME)
#error wrong private screen realm configuration
#endif
#include "src/worker_runtime.h"
extern int screen_exchange(void *,size_t,int);
#define transfer screen_exchange
#define main unused_worker_main
#include "src/js_worker.c"
#undef main
#undef transfer

int screen_execute(const ScriptPage *input,const ProgramInfo *program,const char *source){
    (void)transfer;
    if(!input||!program||!source||input->scripts!=1||input->local_inputs||input->local_inline||
       input->capture_allowed||input->capture_all||input->mse_allowed>1||input->progressive>input->mse_allowed||
       !wire_identify(input,FRAME_DOCUMENT,input->document_id,0)||
       input->offsets[1]!=strlen(source)+1||input->offsets[1]>4096||program->kind!=CLASSIC_DEFER)return 0;
    memcpy(&page,input,SCRIPT_HEADER+input->count*sizeof(JNode));
    source_bytes=malloc(page.offsets[1]);program_info=malloc(sizeof *program);
    if(!source_bytes||!program_info)return 0;
    memcpy(program_info,program,sizeof *program);
    memcpy(source_bytes,source,page.offsets[1]);
    JSRuntime *rt=JS_NewRuntime();
    if(!rt)return 0;
    JS_SetCanBlock(rt,0);
    JS_SetMemoryLimit(rt,16u*1024*1024);
    JS_SetMaxStackSize(rt,384u*1024);
    JSContext *c=JS_NewContext(rt);
    if(!c||clock_gettime(CLOCK_MONOTONIC,&start))return 0;
    JS_SetInterruptHandler(rt,interrupt,NULL);
    int status=execute(c,rt,1);
    JS_FreeContext(c);JS_FreeRuntime(rt);
    free(source_bytes);free(program_info);
    return !status;
}
