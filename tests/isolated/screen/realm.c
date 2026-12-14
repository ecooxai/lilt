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

int screen_execute(const ScriptPage *input,const ProgramInfo *program,const char *const *source){
    (void)transfer;
    if(!input||!program||!source||input->scripts<1||input->scripts>2||input->local_inputs||input->local_inline||
       input->capture_allowed||input->capture_all||input->mse_allowed>1||input->progressive>input->mse_allowed||
       !wire_identify(input,FRAME_DOCUMENT,input->document_id,0)||
       input->offsets[0]||input->offsets[input->scripts]>4096)return 0;
    for(unsigned i=0;i<input->scripts;i++){
        if(!source[i]||input->offsets[i+1]<=input->offsets[i]||
           input->offsets[i+1]-input->offsets[i]!=strlen(source[i])+1||
           program[i].kind!=(i?CLASSIC_SYNC:CLASSIC_DEFER)||
           !program_valid(program+i,input->count,i?program[i-1].order:0))return 0;
    }
    memcpy(&page,input,SCRIPT_HEADER+input->count*sizeof(JNode));
    source_bytes=malloc(page.offsets[page.scripts]);program_info=malloc(page.scripts*sizeof *program);
    if(!source_bytes||!program_info)return 0;
    memcpy(program_info,program,page.scripts*sizeof *program);
    for(unsigned i=0;i<page.scripts;i++)
        memcpy(source_bytes+page.offsets[i],source[i],page.offsets[i+1]-page.offsets[i]);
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
