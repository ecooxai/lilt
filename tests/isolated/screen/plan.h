#ifndef LILT_SCREEN_PLAN_H
#define LILT_SCREEN_PLAN_H
#include <glib.h>
#include <string.h>
#include "wire.h"
#include "film.h"
#include "build/isolated/screen/catalog.h"

/* Synthetic HTTPS only. The two ports come from the trusted test controller,
 * not the renderer. Exact destinations and methods are private to this role. */
enum { MANIFEST=13, QUERY_SLOT=1, SHARE_YES=1, SHARE_NO=2, CATALOG=5, RESULTS=6, PAGE_MAX=12288,
       SCRIPT_MAX_BYTES=4096, DATA_MAX=64, POLICY_MAX=180 };
typedef struct {
    Record boot;
    char site[48],peer[48],article[80],asset[80],second[80],resource[80],policy[POLICY_MAX];
} Plan;

static inline int is_catalog(unsigned role){return role==CATALOG||role==RESULTS;}
static inline unsigned manifest_count(unsigned role){return is_catalog(role)?3:2;}
static inline int make_plan(Plan *p,Record boot){
    if(!match(boot,boot,INIT,0)||boot.a==boot.b||boot.a<1024||boot.a>65535||
       boot.b<1024||boot.b>65535||(boot.c!=SHARE_YES&&boot.c!=SHARE_NO&&!is_movie(boot.c)&&!is_catalog(boot.c))||boot.d)return 0;
    p->boot=boot;
    g_snprintf(p->site,sizeof p->site,"https://127.0.0.1:%u",boot.a);
    g_snprintf(p->peer,sizeof p->peer,"https://127.0.0.1:%u",boot.b);
    p->second[0]=0;
    if(is_catalog(boot.c)){
        g_snprintf(p->article,sizeof p->article,"%s%s",p->site,
            boot.c==CATALOG?"/catalog":"/results?q=light");
        g_snprintf(p->asset,sizeof p->asset,"%s/view.js",p->site);
        g_snprintf(p->second,sizeof p->second,"%s/model.js",p->site);
        g_snprintf(p->resource,sizeof p->resource,"%s%s",p->site,
            boot.c==CATALOG?"/results?q=light":"/film");
        /* No connect-src. Native navigation must additionally match the
         * destination through the independent host-side plan. */
        g_strlcpy(p->policy,
            "default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; base-uri 'none'",
            sizeof p->policy);
        return 1;
    }
    if(is_movie(boot.c)){
        g_snprintf(p->article,sizeof p->article,"%s/film",p->site);
        g_snprintf(p->asset,sizeof p->asset,"%s/film.js",p->site);
        g_snprintf(p->resource,sizeof p->resource,"%s/%s/",p->peer,boot.c==STREAM?"stream":"part");
        g_snprintf(p->policy,sizeof p->policy,
            "default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; base-uri 'none'; media-src blob:; connect-src %s",
            p->peer);
        return 1;
    }
    g_snprintf(p->article,sizeof p->article,"%s/lesson",p->site);
    g_snprintf(p->asset,sizeof p->asset,"%s/actions.js",p->site);
    g_snprintf(p->resource,sizeof p->resource,"%s/tone",p->peer);
    g_snprintf(p->policy,sizeof p->policy,
        "default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; base-uri 'none'; connect-src %s",
        boot.c==SHARE_YES?p->peer:"'none'");
    return 1;
}
static inline int pinned(const void *data,size_t n,const char *sha){
    g_autofree char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,data,n);
    return digest&&!strcmp(digest,sha);
}
static inline int approved_body(const Plan *p,const guint8 *body,size_t size){
    if(p->boot.c==CATALOG)return size==CATALOG_ROOT_SIZE&&pinned(body,size,CATALOG_ROOT_SHA);
    if(p->boot.c==RESULTS)return size==CATALOG_RESULTS_SIZE&&pinned(body,size,CATALOG_RESULTS_SHA);
    size_t n=strlen(p->resource);
    if(is_movie(p->boot.c))return size==FILM_PREFIX_SIZE+n+FILM_SUFFIX_SIZE&&size<=PAGE_MAX&&
        pinned(body,FILM_PREFIX_SIZE,FILM_PREFIX_SHA)&&!memcmp(body+FILM_PREFIX_SIZE,p->resource,n)&&
        pinned(body+FILM_PREFIX_SIZE+n,FILM_SUFFIX_SIZE,FILM_SUFFIX_SHA);
    return size==PREFIX_SIZE+n+SUFFIX_SIZE&&size<=PAGE_MAX&&
        pinned(body,PREFIX_SIZE,PREFIX_SHA)&&!memcmp(body+PREFIX_SIZE,p->resource,n)&&
        pinned(body+PREFIX_SIZE+n,SUFFIX_SIZE,SUFFIX_SHA);
}
static inline int approved_source(const Plan *p,const guint8 *body,size_t size){
    if(is_catalog(p->boot.c))return size==CATALOG_VIEW_SIZE+CATALOG_MODEL_SIZE&&
        size<=SCRIPT_MAX_BYTES&&pinned(body,CATALOG_VIEW_SIZE,CATALOG_VIEW_SHA)&&
        pinned(body+CATALOG_VIEW_SIZE,CATALOG_MODEL_SIZE,CATALOG_MODEL_SHA);
    if(is_movie(p->boot.c))return size==FILM_PROGRAM_SIZE&&size<=SCRIPT_MAX_BYTES&&pinned(body,size,FILM_PROGRAM_SHA);
    return size==PROGRAM_BODY_SIZE&&size<=SCRIPT_MAX_BYTES&&pinned(body,size,PROGRAM_BODY_SHA);
}
static inline int approved_data(const void *body,size_t size){
    static const char a[]="{\"palette\":\"gold\"}",b[]="{\"palette\":\"mint\"}";
    return (size==sizeof a-1&&!memcmp(body,a,size))||(size==sizeof b-1&&!memcmp(body,b,size));
}
static inline int gate_query(Record request,Record init,unsigned n){
    return n>0&&n<MAX_FRAMES&&match(request,init,FETCH,n)&&
           request.a==QUERY_SLOT&&request.b==1&&request.c>0&&request.c<=n&&!request.d;
}
#endif
