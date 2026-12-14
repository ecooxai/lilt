#ifndef LILT_TRIAL_KNOWN_H
#define LILT_TRIAL_KNOWN_H
/* Fixed-origin loaders shared by the command-line fixture runner and its GTK integration. */
#include "src/net.c"
#include "src/classic_policy.h"
#include "trial_fetch.h"
#include <stdio.h>

void run_fixture_scripts(Document *d,gboolean gui,GCancellable *cancel);
static int acquire(Document *d,const Response *r,SoupSession *session){
    if(!classic_document(d,r))return 0;
    size_t budget=131072;
    guint requested=0,accepted=0;
    for(guint i=0;i<d->nodes->len&&requested<24&&budget;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        gboolean hint=tag(n,"link")&&!g_ascii_strcasecmp(attr(n,"rel"),"modulepreload");
        gboolean module=!g_ascii_strcasecmp(attr(n,"type"),"module");
        const char *src=attr(n,hint?"href":"src");
        if((!tag(n,"script")&&!hint)||n->script||!*src||field_has(n,"crossorigin")||
           (field_has(n,"nomodule")&&!module)||field_has(n,"nonce"))continue;
        if(*attr(n,"type")&&!module&&!classic_mime(attr(n,"type")))continue;
        char *url=resolve_url(d->url,src);
        if(!url||!origin_allows(&d->origin,url)){g_free(url);continue;}
        requested++;
        Response *js=request(url,d->url,budget,session,NULL,NULL);
        if(js){
            gsize bytes=g_bytes_get_size(js->body);
            if(classic_source(d,n,js,budget)){
                if(!hint)accepted++;
                budget-=bytes+1;
            }else budget=bytes>=budget?0:budget-bytes;
            free_response(js);
        }
        g_free(url);
    }
    return (int)accepted;
}
#endif
