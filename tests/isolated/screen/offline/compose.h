/* In-memory only, after ordinary v5 source acceptance. No file handles,
 * display, codec, GPU or network client are available in this process.
 * No fixture names, object positions, colors or reference hashes here. */
#if !defined(LILT_BUNDLE_FRAME) || !defined(LILT_ENTRY_FRAME) || defined(LILT_TEST_NETWORK) || \
    defined(LILT_V8_OBSERVER) || defined(LILT_LOCAL_WEBGPU) || defined(LILT_PINNED_PAINT) || \
    defined(LILT_PINNED_SESSION) || defined(LILT_SCAN_FRAME) || defined(LILT_SOURCE_ONLY_FRAME)
#error incompatible disconnected document configuration
#endif
#include "../wire.h"
enum { PAINT_WIDTH=SW, PAINT_HEIGHT=SH };
#ifdef LILT_LAYOUT_PROOF
int measure_document(Document *d,int width,int height);
#else
#ifndef LILT_ADMISSION_ONLY
extern guint8 *composed[2];
#endif
#ifdef LILT_BOUND_SURFACE
extern int embedded_text_fault(void);
#endif
static int compose_frame(Document *d,unsigned index){
    if(!d||d->policy_incomplete||d->truncated||d->capture_allowed||d->capture_all)return 0;
#ifdef LILT_ADMISSION_ONLY
    if(index)return 0;
#else
    if(index>1||composed[index]||(index&&!composed[0]))return 0;
#endif
    cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,SW,SH);
    cairo_t *context=cairo_create(surface);
    render(d,context,SW,SH);
    cairo_surface_flush(surface);
    const guint32 *data=(const guint32 *)cairo_image_surface_get_data(surface);
    int ok=data&&!d->truncated&&cairo_status(context)==CAIRO_STATUS_SUCCESS&&
           cairo_surface_status(surface)==CAIRO_STATUS_SUCCESS&&
           cairo_image_surface_get_stride(surface)==SW*4;
#ifndef LILT_ADMISSION_ONLY
#ifdef LILT_BOUND_SURFACE
    if(embedded_text_fault()||d->policy_incomplete)ok=0;
#endif
    if(ok){
        guint8 *out=composed[index]=g_malloc(SN);
        for(size_t n=0;n<SW*SH;n++){
            *out++=(guint8)(data[n]>>16);
            *out++=(guint8)(data[n]>>8);
            *out++=(guint8)data[n];
        }
    }
#endif
    cairo_destroy(context);cairo_surface_destroy(surface);
    return ok;
}
#endif
