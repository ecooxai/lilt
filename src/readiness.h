#ifndef LILT_READINESS_H
#define LILT_READINESS_H
/* Parse one document. No resource phase, script worker, page scripts, cookies,
 * title, source, nonce, URL, query or body in the report. This is a rough
 * inventory, not a security decision or evidence of site functionality. */
#include "controls.h"
#include "script_wire.h"

static int readiness(const char *url){
    char tuple[320];
    if(strlen(url)>LILT_MAX_URI||!origin_authority(url,tuple,sizeof tuple))return 2;
    ua_begin();Response *r=fetch(url,NULL,NULL);ua_end();
    if(!r){fputs("Unable to load document\n",stderr);return 1;}
    if(g_ascii_strcasecmp(r->mime,"text/html")){
        printf("{\"status\":%ld,\"html\":false}\n",r->status);
        free_response(r);return 3;
    }
    Document *d=document_from_response(r,NULL);
    if(!d){free_response(r);return 1;}
    gsize size=0;
    const char *body=g_bytes_get_data(r->body,&size);
    guint classic=0,modules=0,data=0,inline_count=0,external=0,empty=0;
    guint local=0,other=0,allowed=0,matched=0,video=0,forms=0,inputs=0,iframes=0;
    guint projected=0,oversize=0,settings=0,total=0,largest=0,handlers=0;
    gboolean complete=!d->policy_incomplete&&!d->truncated;
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(n->text||!n->parent)continue;
        if(!tag(n,"script")&&!tag(n,"meta")){
            projected++;
            if(tag(n,"video"))video++;
            if(tag(n,"form"))forms++;
            if(tag(n,"input"))inputs++;
            if(tag(n,"iframe"))iframes++;
            if(field_has(n,"onclick")||field_has(n,"onload"))handlers++;
            size_t text=0;
            for(Node *k=n->first;k;k=k->next)if(k->text)text+=strlen(k->text);
            if(text>=TEXT||strlen(n->name)>=64||strlen(attr(n,"class"))>=256||
                strlen(attr(n,"style"))>=INLINE_CSS||strlen(attr(n,"id"))>=128)oversize++;
        }
        if(!tag(n,"script")||template_content(n))continue;
        const char *type=attr(n,"type");
        if(!g_ascii_strcasecmp(type,"module"))modules++;
        else if((!*type||!g_ascii_strcasecmp(type,"text/javascript")||
                 !g_ascii_strcasecmp(type,"application/javascript"))&&!field_has(n,"nomodule"))classic++;
        else {data++;continue;}
        if(field_has(n,"nonce")||field_has(n,"integrity"))settings++;
        if(field_has(n,"src")){
            external++;
            if(!*attr(n,"src"))continue;
            g_autofree char *target=resolve_url(d->base,attr(n,"src"));
            if(!target)continue;
            if(origin_allows(&d->origin,target)){
                local++;
                if(policy_url(d,CSP_SCRIPT_ELEM,target))allowed++;
            }else if(origin_authority(target,tuple,sizeof tuple))other++;
        }else if(n->raw_length){
            inline_count++;total+=n->raw_length;largest=MAX(largest,n->raw_length);
            if(complete&&n->raw_offset<=size&&n->raw_length<=size-n->raw_offset){
                g_autofree char *text=g_strndup(body+n->raw_offset,n->raw_length);
                if(policy_inline(d,CSP_SCRIPT_ELEM,n,text))matched++;
            }
        }else empty++;
    }
    printf("{\"status\":%ld,\"html\":true,\"same_entry_origin\":%d,\"response_bytes\":%zu,"
           "\"complete\":%d,\"node_count\":%u,\"dom_candidates\":%u,\"node_limit\":%d,"
           "\"oversize_fields\":%u,\"video_tags\":%u,\"forms\":%u,\"inputs\":%u,"
           "\"iframes\":%u,\"inline_event_tags\":%u,\"has_policy\":%d,"
           "\"classic\":%u,\"module\":%u,\"data_or_other\":%u,\"empty\":%u,"
           "\"inline\":%u,\"inline_bytes\":%u,\"largest_inline_bytes\":%u,"
           "\"external\":%u,\"same_origin\":%u,\"other_origin\":%u,"
           "\"script_limit\":%d,\"program_limit\":%d,\"nonce_or_sri\":%u,"
           "\"inline_policy_matches\":%u,\"same_origin_policy_matches\":%u,"
           "\"subresource_loads\":0,\"scripts_run\":0,\"remote_execution\":false}\n",
           r->status,same_origin(url,d->url),(size_t)size,complete,d->nodes->len,projected,NODES,
           oversize,video,forms,inputs,iframes,handlers,d->policy!=NULL,classic,modules,data,empty,
           inline_count,total,largest,external,local,other,SCRIPT_LIMIT,PROGRAM,settings,matched,allowed);
    int rc=r->status>=400?3:0;free_document(d);free_response(r);return rc;
}
#endif
