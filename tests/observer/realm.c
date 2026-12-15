/* Same instrumented QuickJS core as our isolated fixture worker. Do not
 * compile in the network broker or call the normal subprocess protocol. */
#if defined(LILT_TEST_NETWORK)
#error Disposable observer has no network
#endif
#if defined(LILT_PINNED_SESSION) || defined(LILT_BOOTSTRAP_SESSION)
#if defined(LILT_BOOTSTRAP_SESSION)
#if defined(LILT_PINNED_SESSION) || !defined(LILT_TYPED_FIXTURE) || !defined(LILT_ENTRY_FRAME) || !defined(LILT_ISOLATED_ENTRY) || defined(LILT_V8_OBSERVER) || defined(LILT_BUNDLE_FRAME)
#error bounded private typed startup only
#endif
#elif !defined(LILT_ISOLATED_ENTRY) || !defined(LILT_BUNDLE_FRAME) || defined(LILT_V8_OBSERVER)
#error the offline session has a single checked fixture and runtime
#endif
#include "src/worker_runtime.h"
/* The outer harness still uses its private two-pipe ABI. The inner page
 * action loop exchanges complete DOM frames with the in-memory renderer.
 * No script can read further inputs or write to the outer result pipe. */
extern int session_transfer(void *,size_t,int);
#define transfer session_transfer
#endif
#define main unused_interactive_entry
#include "src/js_worker.c"
#undef main
#if defined(LILT_PINNED_SESSION) || defined(LILT_BOOTSTRAP_SESSION)
#undef transfer
#endif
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
#ifdef LILT_OFFLINE_PAIR
        if(!program_valid(info+i,input->count,i?info[i-1].order:0)||
           page.descriptor[i]!=(info[i].kind==SCRIPT_DESCRIPTOR))return 0;
        if(page.descriptor[i]){
            if(n||programs[i])return 0;
            continue;
        }
#endif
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
#if defined(LILT_PINNED_SESSION) || defined(LILT_BOOTSTRAP_SESSION)
    (void)transfer; /* the outer process, not this translation unit, owns the pipes */
    int status=execute(c,rt,1);
#else
    int status=execute(c,rt,0);
#endif
    JS_FreeContext(c);JS_FreeRuntime(rt);
    free(source_bytes);free(program_info);source_bytes=NULL;program_info=NULL;
#if defined(LILT_PINNED_SESSION) || defined(LILT_BOOTSTRAP_SESSION)
    if(status)return 0;
    *returned=NULL; /* already delivered and validated in session_transfer */
#else
    if(status||!wire_seal(&page,FRAME_INITIAL,0))return 0;
    *returned=&page;
#endif
    return 1;
}

#ifdef LILT_V8_OBSERVER
#if !defined(LILT_ISOLATED_ENTRY) || !defined(LILT_ENTRY_FRAME) || defined(LILT_TEST_NETWORK)
#error Isolated V8 is restricted to the disconnected entry worker.
#endif
int isolated_v8_start(void){return !v8_before_input();}
#endif
