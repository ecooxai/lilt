#ifndef LILT_TRIAL_FETCH_H
#define LILT_TRIAL_FETCH_H
#include "src/fetch_wire.h"
#include "src/script_wire.h"

#include "trial_lease.h"
static void release_grant(gpointer data){
    TrialLease *grant=data;
    if(grant){
        g_clear_object(&grant->authority);g_free(grant->agent);
        g_free(grant->url);g_free(grant->peer);g_free(grant);
    }
}
static GPrivate active_grant=G_PRIVATE_INIT(release_grant);
static gboolean connect_allowed(const char *policy,const char *peer){
    if(!classic_policy(policy))return FALSE;
    gboolean fallback=FALSE,connect=FALSE,seen=FALSE;
    char **lines=g_strsplit(policy,";",32);
    for(guint i=0;lines[i];i++){
        char *p=g_strstrip(lines[i]);gsize n=strcspn(p," \t\r\n\f");
        if(!p[n])continue;
        p[n++]=0;char *value=g_strstrip(p+n);
        if(!g_ascii_strcasecmp(p,"connect-src")){
            if(seen){connect=FALSE;break;}
            seen=TRUE;connect=peer?!strcmp(value,peer):!g_ascii_strcasecmp(value,"'self'");
        }else if(!g_ascii_strcasecmp(p,"default-src"))
            fallback=!peer&&!g_ascii_strcasecmp(value,"'self'");
    }
    g_strfreev(lines);return seen?connect:fallback;
}
static void start_peer(Document *d,const Response *r,SoupSession *s,const char *peer){
    g_assert_null(g_private_get(&active_grant));
    TrialLease *lease=g_new0(TrialLease,1);
    lease->url=g_strdup(d->url);lease->origin=d->origin;
    lease->agent=g_strdup(ua_current());
    /* This trial's accepted script policy is restricted to a single 'self'
     * tuple (or inline hashes/nonces with no external permission). Freeze
     * that authorization before the page runs. No mutable DOM in the broker. */
    lease->allow_script=classic_document(d,r)&&policy_url(d,CSP_SCRIPT_ELEM,d->url);
    lease->script_bytes=d->source_bytes_left;lease->script_hops=d->source_hops_left;
    lease->script_slots=d->source_slots_left;
    d->source_bytes_left=d->source_hops_left=d->source_slots_left=0;
    lease->get_bytes=TRIAL_RESOURCE*TRIAL_OPERATIONS;
    lease->get_hops=2*TRIAL_OPERATIONS;
    lease->range_hops=2*TRIAL_RANGES;lease->range_bytes=TRIAL_TOTAL;
    if(g_str_has_prefix(d->url,"https://"))lease->authority=g_object_ref(soup_session_get_tls_database(s));
    lease->allow_connect=connect_allowed(r->csp,NULL)&&policy_url(d,CSP_CONNECT,d->url);
    if(peer&&connect_allowed(r->csp,peer)&&policy_url(d,CSP_CONNECT,peer))lease->peer=g_strdup(peer);
    for(guint i=0;(lease->allow_connect||lease->peer)&&i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!tag(n,"meta")||g_ascii_strcasecmp(attr(n,"http-equiv"),"content-security-policy"))continue;
        if(!connect_allowed(attr(n,"content"),NULL))lease->allow_connect=FALSE;
        if(lease->peer&&!connect_allowed(attr(n,"content"),lease->peer))g_clear_pointer(&lease->peer,g_free);
    }
    g_private_set(&active_grant,lease);
}
static inline void start_network(Document *d,const Response *r,SoupSession *s){start_peer(d,r,s,NULL);}
static void stop_network(void){g_private_replace(&active_grant,NULL);}
gboolean trial_bind(const Document *doc,GSubprocess *proc){
    TrialLease *grant=g_private_get(&active_grant);
    if(!grant||!doc->origin.document_id||grant->origin.document_id!=doc->origin.document_id||
       !origin_allows(&grant->origin,doc->url)||strcmp(grant->url,doc->url))return FALSE;
    g_private_set(&active_grant,NULL); /* ownership moves with the subprocess */
    g_object_set_data_full(G_OBJECT(proc),TRIAL_LEASE,grant,release_grant);
    return TRUE;
}
/* Script loads have an independent directive, MIME gate, source budget and
 * integrity check. Never promote a Fetch response to executable content. */
GBytes *trial_classic(TrialLease *d,const TrialQuery *q,TrialResult *out,GCancellable *cancel){
    if(!d||!d->allow_script||!d->script_slots||q->kind!=TRIAL_SCRIPT||q->cors||d->script_bytes<2||!d->script_hops||
       !d->origin.document_id||q->document_id!=d->origin.document_id||g_cancellable_is_cancelled(cancel)||
       !*q->target||!g_utf8_validate(q->target,-1,NULL)||strpbrk(q->target,"\\\r\n\t")||
       !g_utf8_validate(q->integrity,-1,NULL))return NULL;
    g_autofree char *url=resolve_url(d->url,q->target);
    if(!url||strlen(url)>=TRIAL_URL||!origin_allows(&d->origin,url))return NULL;
    char *fragment=strchr(url,'#');if(fragment)*fragment=0;
    g_autoptr(GMainContext) io=g_main_context_new();g_main_context_push_thread_default(io);
    SoupSession *session=soup_session_new_with_options("timeout",1u,"user-agent",d->agent,NULL);
    soup_session_set_proxy_resolver(session,NULL);
    if(d->authority)soup_session_set_tls_database(session,d->authority);
    ResourceBudget b;
    budget_start(&b,cancel,500*G_TIME_SPAN_MILLISECOND,d->script_bytes,d->script_hops);
    Response *r=request_with_origin(url,d->url,MIN(d->script_bytes-1,(gsize)TRIAL_SCRIPT_MAX),
                                    session,cancel,NULL,NULL,&b);
    gboolean timely=budget_finish(&b);
    d->script_bytes=b.left;d->script_hops=b.hops;
    g_object_unref(session);g_main_context_pop_thread_default(io);
    GBytes *bytes=NULL;
    if(timely&&r&&r->status==200&&classic_mime(r->mime)&&origin_allows(&d->origin,r->url)&&
       strlen(r->url)<sizeof out->url&&d->script_bytes&&
       (!*q->integrity||integrity_matches(q->integrity,r->body))){
        gsize len=0;const char *data=g_bytes_get_data(r->body,&len);
        if(len&&len<=TRIAL_SCRIPT_MAX&&g_utf8_validate(data,(gssize)len,NULL)){
            out->status=200;out->bytes=(guint)len;out->redirected=strcmp(url,r->url)!=0;
            g_strlcpy(out->url,r->url,sizeof out->url);g_strlcpy(out->mime,r->mime,sizeof out->mime);
            bytes=g_bytes_ref(r->body);d->script_slots--;d->script_bytes--; /* terminating NUL */
        }
    }
    free_response(r);return bytes;
}
void trial_answer(TrialLease *d,const TrialQuery *q,TrialResult *out,GCancellable *cancel){
    gboolean window=q->kind==TRIAL_RANGE;
    if(!d||(window?(!d->range_bytes||!d->range_hops||!trial_range_ok(q->first,q->last)):
        (!d->get_bytes||!d->get_hops))||(!d->allow_connect&&!d->peer)||!d->origin.document_id||q->document_id!=d->origin.document_id||
       g_cancellable_is_cancelled(cancel)||
       !*q->target||!g_utf8_validate(q->target,-1,NULL)||strpbrk(q->target,"\\\r\n\t"))return;
    char *url=resolve_url(d->url,q->target);
    if(!url||strlen(url)>=TRIAL_URL){g_free(url);return;}
    gboolean shared=!origin_allows(&d->origin,url);
    if(shared?(window||!q->cors||!d->peer||!same_origin(d->peer,url)):!d->allow_connect){g_free(url);return;}
    /* No fragments, user information, non-HTTP protocols or credentials. */
    char *fragment=strchr(url,'#');if(fragment)*fragment=0;
    /* Create the session on its actual I/O thread. A private TLS root can
     * only apply to this one ephemeral broker, never to the ordinary app. */
    GMainContext *io=g_main_context_new();g_main_context_push_thread_default(io);
    SoupSession *session=soup_session_new_with_options("timeout",1u,"user-agent",d->agent,NULL);
    soup_session_set_proxy_resolver(session,NULL);
    if(d->authority)soup_session_set_tls_database(session,d->authority);
    const char *owner=shared?d->peer:d->url;
    ResourceBudget b;
    ByteInterval interval={.first=q->first,.last=q->last,.ceiling=TRIAL_TOTAL};
    gsize limit=window?TRIAL_WINDOW:TRIAL_RESOURCE;
    gsize *remaining=window?&d->range_bytes:&d->get_bytes;
    unsigned *hops=window?&d->range_hops:&d->get_hops;
    budget_start(&b,cancel,850*G_TIME_SPAN_MILLISECOND,*remaining,*hops);
    Response *reply=request_interval(url,owner,limit,session,cancel,NULL,
                                     shared?origin_string(&d->origin):NULL,&b,window?&interval:NULL);
    gboolean timely=budget_finish(&b);*remaining=b.left;*hops=b.hops;
    if(!timely)g_clear_pointer(&reply,free_response);
    g_object_unref(session);
    g_main_context_pop_thread_default(io);g_main_context_unref(io);
    gboolean raw=reply&&(!g_ascii_strcasecmp(reply->mime,"application/octet-stream")||
        !g_ascii_strcasecmp(reply->mime,"audio/mp4")||!g_ascii_strcasecmp(reply->mime,"audio/webm")||
        !g_ascii_strcasecmp(reply->mime,"video/mp4")||!g_ascii_strcasecmp(reply->mime,"video/webm"));
    if(reply&&same_origin(owner,reply->url)&&reply->status>=200&&reply->status<600&&
       (raw||!g_ascii_strcasecmp(reply->mime,"text/plain")||!g_ascii_strcasecmp(reply->mime,"application/json"))&&
       strlen(reply->url)<sizeof out->url&&strlen(reply->mime)<sizeof out->mime){
        gsize len=0;const char *body=g_bytes_get_data(reply->body,&len);
        if(len<=limit&&(raw||(!window&&(!len||g_utf8_validate(body,(gssize)len,NULL))))){
            out->total=interval.total;
            if(window)g_strlcpy(out->etag,interval.etag,sizeof out->etag);
            out->cors=shared;
            out->status=(guint)reply->status;out->bytes=(guint)len;
            out->redirected=strcmp(url,reply->url)!=0;
            g_strlcpy(out->mime,reply->mime,sizeof out->mime);
            g_strlcpy(out->url,reply->url,sizeof out->url);
            if(len)memcpy(out->data,body,len);
        }
    }
    free_response(reply);g_free(url);
}
#endif
