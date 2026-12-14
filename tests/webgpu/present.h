#ifndef LILT_WEBGPU_PRESENT_H
#define LILT_WEBGPU_PRESENT_H
/* One-shot adapter session for bounded local test pages. The JS transport
 * cannot choose a driver, GPU process path, generation or output pathname.
 * Validate the host's immutable canvas identity and shape at presentation. */
#include "gpu/host.h"
#include <math.h>
typedef struct {
    uint64_t document;
    uint32_t generation,mode;
    gboolean consumed;
} CanvasLease;
static gboolean canvas_dimension(const JNode *node,const char *key,guint fallback,guint *out){
    *out=fallback;gboolean seen=FALSE;
    for(guint j=0;j<EXTRA_ATTRS;j++){
        const JAttr *a=node->attrs+j;
        if(!a->present||strcmp(a->name,key))continue;
        if(seen||!*a->value)return FALSE;
        seen=TRUE;guint v=0;
        for(const char *s=a->value;*s;s++){
            if(!g_ascii_isdigit(*s))return FALSE;
            v=v*10+(guint)(*s-'0');if(v>LG_WIRE_SIDE)return FALSE;
        }
        if(!v)return FALSE;
        *out=v;
    }
    return TRUE;
}
static gboolean canvas_color(const float color[4]){
    if(!isfinite(color[3])||color[3]<0||color[3]>1)return FALSE;
    for(unsigned k=0;k<3;k++)if(!isfinite(color[k])||color[k]<0||color[k]>color[3])return FALSE;
    return TRUE;
}
static gboolean canvas_valid(const CanvasLease *lease,const ScriptPage *before,const ScriptPage *after){
    /* apply_page must have already validated NUL termination, names,
     * ownership and hierarchy of the complete returned DOM. */
    if(!lease->document||!lease->generation||lease->consumed||
       lease->document!=before->document_id||lease->document!=after->document_id||
       lease->generation!=before->web_generation||lease->generation!=after->web_generation||
       lease->mode!=before->web_mode||lease->mode!=after->web_mode||
       before->count>NODES||after->count>NODES||after->count<before->count)return FALSE;
    const LgWebFrame *f=&after->web_output;
    if(!f->frame){
        static const LgWebFrame blank;
        return !memcmp(f,&blank,sizeof *f);
    }
    if(f->frame!=1||f->generation!=lease->generation||f->node>=before->count||
       (lease->mode!=LG_HARDWARE&&lease->mode!=LG_SOFTWARE)||
       f->count>LG_MAX_VERTICES||f->count%3||!canvas_color(f->clear))return FALSE;
    const JNode *original=before->nodes+f->node,*updated=after->nodes+f->node;
    if(strcmp(original->name,"canvas")||strcmp(updated->name,"canvas")||
       original->index==ORIGINAL_ROOT||updated->index!=original->index)return FALSE;
    unsigned i=f->node;
    for(unsigned n=0;n<after->count&&i<after->count;n++)i=after->nodes[i].parent;
    if(i!=ORIGINAL_ROOT)return FALSE;
    for(unsigned which=0;which<2;which++){
        const JNode *a=which?updated:original;
        guint width,height;
        if(!canvas_dimension(a,"width",300,&width)||!canvas_dimension(a,"height",150,&height)||
           f->width!=width||f->height!=height)return FALSE;
    }
    for(unsigned j=0;j<f->count;j++){
        const LgVertex *v=f->vertices+j;
        if(!isfinite(v->x)||!isfinite(v->y)||fabsf(v->x)>1||fabsf(v->y)>1||!canvas_color(v->rgba))return FALSE;
    }
    return TRUE;
}
static gboolean canvas_present(CanvasLease *lease,const char *tools,const ScriptPage *before,
                               const ScriptPage *after,Node **published){
    if(!canvas_valid(lease,before,after))return FALSE;
    lease->consumed=TRUE;
    const LgWebFrame *f=&after->web_output;
    if(!f->frame)return TRUE;
    Node *node=published[f->node];
    if(!node||!tag(node,"canvas")||node->pix)return FALSE;
    gsize len=(gsize)f->width*f->height*4u;
    g_autofree guint8 *pixels=g_try_malloc(len);
    if(!pixels||lg_host_submit(tools,(LgMode)lease->mode,lease->generation,1,
            f->width,f->height,f->clear,f->vertices,f->count,pixels,len)!=LG_OK)return FALSE;
    /* The worker emits premultiplied RGBA. GdkPixbuf expects straight
     * colors. Reject malformed output before it becomes a paint source. */
    for(gsize i=0;i<len;i+=4){
        unsigned alpha=pixels[i+3];
        if(alpha==255)continue;
        for(unsigned k=0;k<3;k++){
            unsigned v=pixels[i+k];if(v>alpha)return FALSE;
            pixels[i+k]=alpha?(guint8)((v*255u+alpha/2u)/alpha):0;
        }
    }
    g_autoptr(GBytes) bytes=g_bytes_new_take(g_steal_pointer(&pixels),len);
    node->pix=gdk_pixbuf_new_from_bytes(bytes,GDK_COLORSPACE_RGB,TRUE,8,
            (int)f->width,(int)f->height,(int)f->width*4);
    return node->pix!=NULL;
}
#endif
