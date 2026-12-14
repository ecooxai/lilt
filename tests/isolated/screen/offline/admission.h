/* Application-level preflight instrumentation for the offline consumer.
 * Never link a JS engine or a viewer into this executable. The ordinary
 * 96-byte aggregate struct has a distinct schema on this binary; the host
 * validates the selected executable and all field relationships. */
#if !defined(LILT_OFFLINE_SURFACE) || !defined(LILT_BUNDLE_FRAME) || \
    !defined(LILT_ADMISSION_ONLY) || defined(LILT_TEST_NETWORK)
#error invalid admission target
#endif
#include "pipe.h"
#include "src/url_core.h"
enum { A_STATE, A_TYPE, A_MODULE, A_EMPTY, A_POLICY, A_URL, A_RESOURCE, A_INLINE };
enum { A_SLOTS=10,A_BAD_STATE,A_CATALOG,A_DENIAL,A_WIRE,A_APPROVED,A_LAYOUT };
enum { A_PAINT_OK=1,A_GLYPH,A_TEXT_LIMIT,A_RENDER };
#define TRACK(category) (++out->reports[(category)])
#define HOLD(category) do{out->marker=(category);out->status=OBS_REJECTED;}while(0)
extern int embedded_text_fault(void);

static int admission_wire(Document *d,ObserverResult *out,unsigned states){
    g_autoptr(GArray) programs=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=programs};
    g_autofree ScriptPage *p=g_new0(ScriptPage,1);
    d->viewport_w=PAINT_WIDTH;d->viewport_h=PAINT_HEIGHT;
    if(!collect_page(d,p,&set)||p->scripts!=out->accepted+states||
       !wire_seal(p,FRAME_DOCUMENT,0)||p->count==0)return 0;
    unsigned previous=0;
    for(unsigned j=0;j<p->scripts;j++){
        const ProgramInfo *item=&g_array_index(programs,ProgramInfo,j);
        if(!program_valid(item,p->count,previous))return 0;
        previous=item->order;
    }
    out->entry_nodes=p->count;
    return 1;
}
/* Separate the two questions. With accepted document policy but rejected
 * script metadata, static geometry can still be evaluated internally.
 * A successful static layout is NEVER permission to execute that script,
 * display those pixels, request a resource or override the denial. */
static void admission_finish(Document *d,ObserverResult *out){
    if(out->marker<A_SLOTS)return;
    d->viewport_w=PAINT_WIDTH;d->viewport_h=PAINT_HEIGHT;
#ifdef LILT_LAYOUT_PROOF
    if(measure_document(d,PAINT_WIDTH,PAINT_HEIGHT))out->commit_stage=A_PAINT_OK;
#else
    if(compose_frame(d,0))out->commit_stage=A_PAINT_OK;
#endif
    else{
        int fault=embedded_text_fault();
        out->commit_stage=fault==1?A_GLYPH:fault==2?A_TEXT_LIMIT:A_RENDER;
        if(out->status==OBS_OK)HOLD(A_LAYOUT);
    }
}
