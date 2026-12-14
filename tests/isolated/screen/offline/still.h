/* Single, anonymous document and static CSS only. No URL changes,
 * image downloads, video, scripts, interaction, active content, or
 * resource fallbacks. Require a complete, policy-checked parse. */
#if !defined(LILT_SEALED_STILL) || !defined(LILT_EMBEDDED_TEXT)
#error static single-frame renderer only
#endif
#include "pipe.h"
extern int embedded_text_fault(void);
extern gboolean still_policy_complete(const Document *d);
static int still_frame(Document *d,guint32 size){
    if(!still_policy_complete(d)||!d->root||!d->body||d->rules->len>=LILT_MAX_RULES||
       d->session||d->capture_allowed||d->capture_all||
       d->image_count||d->script_status||d->script_capable||d->synthetic_sources||
       d->buffered_clip||d->buffered_audio||d->buffered_video||d->feed||
       d->policy_incomplete||d->truncated||enable_local_scripts)return 0;
    unsigned slots=0,data=0;
    for(guint j=0;j<d->nodes->len;j++){
        Node *n=g_ptr_array_index(d->nodes,j);
        if(n->script||n->script_url||n->pix||n->virtual_frame||n->scriptable)return 0;
        if(template_content(n))continue;
        if(tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"refresh"))return 0;
        if(!tag(n,"script"))continue;
        if(++slots>SCRIPT_LIMIT||!n->raw_offset||n->raw_offset>size||
           n->raw_length>size-n->raw_offset)return 0;
        /* Never copy even inert script text. Maintain the same rejection
         * limits for unsupported or oversized data declarations. */
        if(state_type(attr(n,"type"))){
            if(field_has(n,"src")||field_has(n,"nomodule")||n->raw_length>STATE_ITEM||
               n->raw_length>STATE_TOTAL-data)return 0;
            data+=n->raw_length;
        }
    }
    d->viewport_w=SW;d->viewport_h=SH;
    return compose_frame(d,0)&&!embedded_text_fault()&&!d->truncated&&!d->policy_incomplete;
}
