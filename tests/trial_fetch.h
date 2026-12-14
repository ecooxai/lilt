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
void trial_answer(const TrialLease *d,const TrialQuery *q,TrialResult *out,GCancellable *cancel){
    if(!d||(!d->allow_connect&&!d->peer)||!d->origin.document_id||q->document_id!=d->origin.document_id||
       g_cancellable_is_cancelled(cancel)||
       !*q->target||!g_utf8_validate(q->target,-1,NULL)||strpbrk(q->target,"\\\r\n\t"))return;
    char *url=resolve_url(d->url,q->target);
    if(!url||strlen(url)>=TRIAL_URL){g_free(url);return;}
    gboolean shared=!origin_allows(&d->origin,url);
    if(shared?(!q->cors||!d->peer||!same_origin(d->peer,url)):!d->allow_connect){g_free(url);return;}
    /* No fragments, user information, non-HTTP protocols or credentials. */
    char *fragment=strchr(url,'#');if(fragment)*fragment=0;
    /* Create the session on its actual I/O thread. A private TLS root can
     * only apply to this one ephemeral broker, never to the ordinary app. */
    GMainContext *io=g_main_context_new();g_main_context_push_thread_default(io);
    SoupSession *session=soup_session_new_with_options("timeout",1u,"user-agent",d->agent,NULL);
    soup_session_set_proxy_resolver(session,NULL);
    if(d->authority)soup_session_set_tls_database(session,d->authority);
    const char *owner=shared?d->peer:d->url;
    Response *reply=request_with_origin(url,owner,TRIAL_RESOURCE,session,cancel,NULL,
                                        shared?origin_string(&d->origin):NULL,NULL);
    g_object_unref(session);
    g_main_context_pop_thread_default(io);g_main_context_unref(io);
    gboolean raw=reply&&(!g_ascii_strcasecmp(reply->mime,"application/octet-stream")||
        !g_ascii_strcasecmp(reply->mime,"audio/mp4")||!g_ascii_strcasecmp(reply->mime,"audio/webm")||
        !g_ascii_strcasecmp(reply->mime,"video/mp4")||!g_ascii_strcasecmp(reply->mime,"video/webm"));
    if(reply&&same_origin(owner,reply->url)&&reply->status>=200&&reply->status<600&&
       (raw||!g_ascii_strcasecmp(reply->mime,"text/plain")||!g_ascii_strcasecmp(reply->mime,"application/json"))&&
       strlen(reply->url)<sizeof out->url&&strlen(reply->mime)<sizeof out->mime){
        gsize len=0;const char *body=g_bytes_get_data(reply->body,&len);
        if(len<=TRIAL_RESOURCE&&(raw||!len||g_utf8_validate(body,(gssize)len,NULL))){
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
