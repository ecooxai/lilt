#ifndef LILT_TRIAL_KNOWN_H
#define LILT_TRIAL_KNOWN_H
/* Fixed-origin loaders shared by the command-line fixture runner and its GTK integration. */
#include "src/net.c"
#include "src/classic_policy.h"
#include "trial_fetch.h"
#include <stdio.h>

void run_fixture_scripts(Document *d,gboolean gui,GCancellable *cancel);
static int acquire_for(Document *d,const Response *r,SoupSession *session,GCancellable *parent,gint64 duration,gsize maximum){
    d->source_bytes_left=d->source_hops_left=d->source_slots_left=0;
    if(!classic_document(d,r)||g_cancellable_is_cancelled(parent))return 0;
    ResourceBudget budget;
    budget_start(&budget,parent,duration,MIN(maximum,(gsize)PROGRAM),32);
    Node *fetched[SCRIPT_LIMIT]={0};
    guint requested=0,approved=0,accepted=0;
    gboolean overflow=FALSE;
    for(guint i=0;i<d->nodes->len&&budget_open(&budget);i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(template_content(n))continue;
        gboolean hint=tag(n,"link")&&!g_ascii_strcasecmp(attr(n,"rel"),"modulepreload");
        gboolean module=!g_ascii_strcasecmp(attr(n,"type"),"module");
        const char *src=attr(n,hint?"href":"src");
        if((!tag(n,"script")&&!hint)||n->script||field_has(n,"crossorigin")||
           (field_has(n,"nomodule")&&!module))continue;
        if(*attr(n,"type")&&!module&&!classic_mime(attr(n,"type")))continue;
        if(approved==G_N_ELEMENTS(fetched)||requested>=SCRIPT_LIMIT){overflow=TRUE;break;}
        if(!hint&&!field_has(n,"src")){
            char *text=inline_source(d,r,n,budget.left);
            if(text){
                n->script=text;fetched[approved++]=n;accepted++;
                budget.left-=n->raw_length+1;
            }
            continue;
        }
        if(!*src)continue;
        char *url=resolve_url(d->url,src);
        if(!url||!origin_allows(&d->origin,url)||!policy_url(d,CSP_SCRIPT_ELEM,url)){g_free(url);continue;}
        requested++;
        gsize allowance=budget.left;
        Response *js=request_with_origin(url,d->url,allowance,session,parent,NULL,NULL,&budget);
        if(js){
            if(budget.left&&classic_source(d,n,js,allowance)){
                fetched[approved++]=n;
                if(!hint)accepted++;
                budget.left--; /* the program terminator */
            }
            free_response(js);
        }
        g_free(url);
    }
    if(!budget_finish(&budget)||overflow){
        /* The canceled batch must never deliver partial code to a new page. */
        for(guint i=0;i<approved;i++){
            g_clear_pointer(&fetched[i]->script,g_free);
            g_clear_pointer(&fetched[i]->script_url,g_free);
        }
        return 0;
    }
    d->source_bytes_left=budget.left;
    d->source_hops_left=budget.hops;
    d->source_slots_left=SCRIPT_LIMIT-approved;
    return (int)accepted;
}
static int acquire(Document *d,const Response *r,SoupSession *session,GCancellable *parent){
    return acquire_for(d,r,session,parent,1500*G_TIME_SPAN_MILLISECOND,PROGRAM);
}
#endif
