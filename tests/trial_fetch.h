#ifndef LILT_TRIAL_FETCH_H
#define LILT_TRIAL_FETCH_H
#include "src/fetch_wire.h"
#include "src/script_wire.h"

/* No command line or document can select a server: the private runner
 * sets these fields for one pinned test, then clears all three. */
static SoupSession *trial_session;
static Document *trial_document;
static gboolean allow_connect;
static gboolean connect_self(const char *policy){
    if(!classic_policy(policy))return FALSE;
    gboolean fallback=FALSE,connect=FALSE,seen=FALSE;
    char **lines=g_strsplit(policy,";",32);
    for(guint i=0;lines[i];i++){
        char *p=g_strstrip(lines[i]);gsize n=strcspn(p," \t\r\n\f");
        if(!p[n])continue;
        p[n++]=0;char *value=g_strstrip(p+n);
        if(!g_ascii_strcasecmp(p,"connect-src")){
            if(seen){connect=FALSE;break;}
            seen=TRUE;connect=!g_ascii_strcasecmp(value,"'self'");
        }else if(!g_ascii_strcasecmp(p,"default-src"))
            fallback=!g_ascii_strcasecmp(value,"'self'");
    }
    g_strfreev(lines);return seen?connect:fallback;
}
static void start_network(Document *d,const Response *r,SoupSession *s){
    trial_document=d;trial_session=s;allow_connect=connect_self(r->csp);
    for(guint i=0;allow_connect&&i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"content-security-policy")&&
           !connect_self(attr(n,"content")))allow_connect=FALSE;
    }
}
static void stop_network(void){
    trial_document=NULL;trial_session=NULL;allow_connect=FALSE;
}
void trial_answer(Document *d,const TrialQuery *q,TrialResult *out){
    if(!trial_document||trial_document!=d||!trial_session||!allow_connect||
       !d->origin.document_id||q->document_id!=d->origin.document_id||
       !*q->target||!g_utf8_validate(q->target,-1,NULL)||strpbrk(q->target,"\\\r\n\t"))return;
    char *url=resolve_url(d->url,q->target);
    if(!url||strlen(url)>=TRIAL_URL||!origin_allows(&d->origin,url)){g_free(url);return;}
    /* No fragments, user information, non-HTTP protocols or credentials. */
    char *fragment=strchr(url,'#');if(fragment)*fragment=0;
    Response *reply=request(url,d->url,TRIAL_RESOURCE,trial_session,NULL,NULL);
    gboolean raw=reply&&(!g_ascii_strcasecmp(reply->mime,"application/octet-stream")||
        !g_ascii_strcasecmp(reply->mime,"audio/mp4")||!g_ascii_strcasecmp(reply->mime,"audio/webm")||
        !g_ascii_strcasecmp(reply->mime,"video/mp4")||!g_ascii_strcasecmp(reply->mime,"video/webm"));
    if(reply&&origin_allows(&d->origin,reply->url)&&reply->status>=200&&reply->status<600&&
       (raw||!g_ascii_strcasecmp(reply->mime,"text/plain")||!g_ascii_strcasecmp(reply->mime,"application/json"))&&
       strlen(reply->url)<sizeof out->url&&strlen(reply->mime)<sizeof out->mime){
        gsize len=0;const char *body=g_bytes_get_data(reply->body,&len);
        if(len<=TRIAL_RESOURCE&&(raw||!len||g_utf8_validate(body,(gssize)len,NULL))){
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
