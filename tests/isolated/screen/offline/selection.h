/* Require a closed set of eligible sources before any dispatch. The
 * collector will only serialize nodes carrying authorized bytes. A denied
 * or missing candidate has no such bytes and is not a VM program.
 * No retry, URL reinterpretation or substitution is allowed. */
#ifndef LILT_PARTIAL_SURFACE
#error only for the disconnected limited-source test
#endif
#include "pipe.h"
extern gboolean still_policy_complete(const Document *d);
static int selection_complete(Document *d,const ObserverResult *r,unsigned states,
                              const Response *doc,const char *header){
    if(!still_policy_complete(d)||!d->root||!d->body||d->session||d->image_count||
       d->capture_allowed||d->capture_all||d->synthetic_sources||d->feed||d->truncated||
       d->policy_incomplete||d->rules->len>=LILT_MAX_RULES||d->script_status||enable_local_scripts||
       strcmp(d->url,INERT_PAGE)||!source_counts(r->candidates,r->accepted,r->missing,r->denied)||
       states>SCRIPT_LIMIT-r->candidates)return 0;
    unsigned granted=0,skipped=0,inert=0;
#ifdef LILT_BOUND_SURFACE
    unsigned external=0,received=0;
    gsize bytes;
    const guint8 *html=g_bytes_get_data(doc->body,&bytes);
#endif
    for(guint j=0;j<d->nodes->len;j++){
        const Node *n=g_ptr_array_index(d->nodes,j);
        if(n->scriptable||n->virtual_frame||n->pix)return 0;
        if(!tag(n,"script")||template_content(n)){
            if(n->script||n->script_url)return 0;
            if(tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"refresh"))return 0;
            continue;
        }
        const char *type=attr(n,"type");
        if(state_type(type)){
            if(!n->script||n->script_url||field_has(n,"src")||field_has(n,"nomodule"))return 0;
            inert++;continue;
        }
#ifdef LILT_BOUND_SURFACE
        if(field_has(n,"src"))external++;
#endif
        if(!n->script){
            if(n->script_url)return 0;
            skipped++;continue;
        }
        if(field_has(n,"nomodule")||(*type&&!classic_mime(type))||
           !entry_policy(header,attr(n,"nonce")))return 0;
        if(field_has(n,"src")){
            unsigned reason=0;
            g_autofree char *url=entry_source(d,n,header,&reason);
            if(!url||reason||!n->script_url||strcmp(n->script_url,url))return 0;
#ifdef LILT_BOUND_SURFACE
            if(received>=active_seal.count)return 0;
            const ScriptGrant *item=&active_seal.grants[received++];
            if(n->raw_offset!=item->end||item->end>bytes||item->end-item->begin<9||
               html[item->end-1]!='>'||g_ascii_strncasecmp((const char *)html+item->begin,"<script",7)||
               memchr(html+item->begin+1,'<',item->end-item->begin-1))return 0;
#endif
        }else{
            g_autofree char *approved=inline_source(d,doc,n,PROGRAM);
            if(n->script_url||!approved||strcmp(approved,n->script))return 0;
        }
        granted++;
    }
#ifdef LILT_BOUND_SURFACE
    if(!timely(&active_seal)||external!=active_seal.seen||received!=active_seal.count||
       external-received!=active_seal.denied||!received)return 0;
#endif
    return granted==r->accepted&&skipped==r->missing+r->denied&&inert==states;
}
