/* Same instrumented QuickJS core as our isolated fixture worker. Do not
 * compile in the network broker or call the normal subprocess protocol. */
#if defined(LILT_TEST_NETWORK)
#error Disposable observer has no network
#endif
#define main unused_interactive_entry
#include "src/js_worker.c"
#undef main
#include "observe.h"
int run_realm(const ScriptPage *input,const ProgramInfo *info,const char *const *programs,ScriptPage **returned){
    if(!input||!input->scripts||input->local_inputs||input->capture_allowed||
       input->capture_all||input->mse_allowed||input->progressive||
       !wire_identify(input,FRAME_DOCUMENT,input->document_id,0))return 0;
    memcpy(&page,input,offsetof(ScriptPage,nodes)+input->count*sizeof(JNode));
    source_bytes=malloc(page.offsets[page.scripts]);
    program_info=calloc(page.scripts,sizeof *program_info);
    if(!source_bytes||!program_info)return 0;
    memcpy(program_info,info,page.scripts*sizeof *program_info);
    for(unsigned i=0;i<page.scripts;i++){
        unsigned off=page.offsets[i],n=page.offsets[i+1]-off;
        if(!programs[i]||strlen(programs[i])+1!=n)return 0;
        memcpy(source_bytes+off,programs[i],n);
    }
    JSRuntime *rt=JS_NewRuntime();if(!rt)return 0;
#ifndef LILT_V8_OBSERVER
    JS_SetCanBlock(rt,0);
#ifdef LILT_BUNDLE_FRAME
    JS_SetMemoryLimit(rt,64u*1024*1024);
#else
    JS_SetMemoryLimit(rt,16u*1024*1024);
#endif
    JS_SetMaxStackSize(rt,384u*1024);
#endif
    JSContext *c=JS_NewContext(rt);if(!c)return 0;
    if(clock_gettime(CLOCK_MONOTONIC,&start))return 0;
    JS_SetInterruptHandler(rt,interrupt,NULL);
    int status=execute(c,rt,0);
    JS_FreeContext(c);JS_FreeRuntime(rt);
    free(source_bytes);free(program_info);source_bytes=NULL;program_info=NULL;
    if(status||!wire_seal(&page,FRAME_INITIAL,0))return 0;
    *returned=&page;
    return 1;
}

#ifdef LILT_V8_OBSERVER
#if !defined(LILT_ISOLATED_ENTRY) || !defined(LILT_ENTRY_FRAME) || defined(LILT_TEST_NETWORK)
#error Isolated V8 is restricted to the disconnected entry worker.
#endif
int isolated_v8_start(void){return !v8_before_input();}
#endif
