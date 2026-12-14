/* All handling of markup, policy, source, script execution and returned
 * records stays inside the restricted observer. No GUI, font or raster work.
 * Reuse the actual engine, not a substitute parser or JS host. */
#include "src/dom.c"
#include "src/scripts.c"
#include "src/classic_policy.h"
#include "observe.h"
#include "pins.h"
#define ROOT "https://lilt.invalid/"
typedef struct {
    const unsigned char *next;
    size_t left;
} Cursor;
typedef struct {
    Response response;
    char *address,*mime,*policy;
    guint32 length;
} Asset;

static int pull(Cursor *c,void *out,size_t n){
    if(n>c->left)return 0;
    memcpy(out,c->next,n);c->next+=n;c->left-=n;
    return 1;
}
static char *part(Cursor *c,size_t n,size_t max){
    if(!n||n>max||n>c->left||memchr(c->next,0,n)||
       !g_utf8_validate((const char *)c->next,n,NULL))return NULL;
    char *text=g_strndup((const char *)c->next,n);
    c->next+=n;c->left-=n;
    return text;
}
static int asset(Cursor *c,Asset *a,unsigned index){
    /* Each record represents a single nonredirected response including
     * effective URL, CSP, Content-Type, status and exact decoded body. */
    guint32 data[6]={0};
    if(!pull(c,data,sizeof data)||data[0]!=200||data[1]!=0)return 0;
    a->address=part(c,data[2],512);
    a->mime=part(c,data[3],128);
    if(data[4])a->policy=part(c,data[4],2048);
    if(!a->address||!a->mime||!g_str_has_prefix(a->address,ROOT)||
       (!index&&(!a->policy||strcmp(a->address,ROOT"lesson")))||
       (index&&data[4])||!data[5]||data[5]>c->left||
       !g_utf8_validate((const char *)c->next,data[5],NULL))return 0;
    a->response=(Response){.url=a->address,.mime=a->mime,.status=200,
        .csp=a->policy,.body=g_bytes_new_static(c->next,data[5])};
    a->length=data[5];c->next+=data[5];c->left-=data[5];
    return 1;
}
static int pinned(const ObserverInput *in,const unsigned char *buf){
    GChecksum *hash=g_checksum_new(G_CHECKSUM_SHA256);if(!hash)return 0;
    g_checksum_update(hash,(const guchar *)in,sizeof *in);
    g_checksum_update(hash,buf,in->bytes);
    const char *digest=g_checksum_get_string(hash);
    int matched=0;
    for(unsigned i=0;i<G_N_ELEMENTS(approved);i++)
        if(!strcmp(approved[i],digest)){matched=1;break;}
    g_checksum_free(hash);return matched;
}
static void stage(Document *d,Asset a[],unsigned count,ObserverResult *out){
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!tag(n,"script"))continue;
        out->candidates++;
        if(field_has(n,"crossorigin")||field_has(n,"nomodule")||
            (*attr(n,"type")&&!classic_mime(attr(n,"type")))){
            out->denied++;continue;
        }
        if(!field_has(n,"src")){
            n->script=inline_source(d,&a[0].response,n,PROGRAM);
            if(n->script)out->accepted++;else out->denied++;
            continue;
        }
        g_autofree char *url=resolve_url(d->url,attr(n,"src"));
        if(!url||!origin_allows(&d->origin,url)||!policy_url(d,CSP_SCRIPT_ELEM,url)){
            out->denied++;continue;
        }
        unsigned j=1;
        while(j<count&&strcmp(url,a[j].address))j++;
        if(j==count){out->missing++;continue;}
        if(classic_source(d,n,&a[j].response,PROGRAM))out->accepted++;else out->denied++;
    }
}
/* A marker is meaningful only if it is the unique original connected
 * element. Never combine fragments of a match across detached duplicates. */
static Node *unique_marker(Document *d,const char *id){
    Node *found=NULL;
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(strcmp(attr(n,"id"),id))continue;
        if(found)return NULL;
        found=n;
    }
    return found&&found->parent==d->body&&d->body->parent==d->html&&d->html->parent==d->root?found:NULL;
}
static int single_text(Node *node,const char *value){
    return node&&node->first&&node->first==node->last&&tag(node->first,"#text")&&
           !g_strcmp0(node->first->text,value);
}
static int apply_scripts(Document *d,ObserverResult *out){
    Node *marker=unique_marker(d,"marker");
    if(!tag(marker,"div")||!single_text(marker,"Waiting")||*attr(marker,"class"))marker=NULL;
    Node *inert=unique_marker(d,"inert");
    if(!tag(inert,"span")||!single_text(inert,"Untouched"))inert=NULL;
    g_autoptr(GArray) programs=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=programs};
    g_autofree ScriptPage *p=g_new0(ScriptPage,1);
    if(!collect_page(d,p,&set)||p->scripts!=out->accepted||!wire_seal(p,FRAME_DOCUMENT,0))return 0;
    Node *nodes[NODES]={0};
    for(unsigned i=0;i<p->count;i++)nodes[i]=g_ptr_array_index(d->nodes,p->nodes[i].index);
    ScriptPage *r=NULL;
    if(!run_realm(p,(const ProgramInfo *)programs->data,set.text,&r)||
       !wire_identify(r,FRAME_INITIAL,p->document_id,0)||r->media_action||r->media_seek_us||
       !apply_page(d,p,r,nodes,NULL,NULL))return 0;
    out->faults=d->script_errors;
    if(!marker||unique_marker(d,"marker")!=marker)return 1;
    if(!strcmp(d->title,"Rendered"))out->marker|=1;
    if(marker->first&&tag(marker->first,"#text")&&!g_strcmp0(marker->first->text,"Ready"))out->marker|=2;
    if(!strcmp(attr(marker,"class"),"verified"))out->marker|=4;
    if(marker->first&&marker->first->next==marker->last&&tag(marker->last,"span")&&
       !strcmp(attr(marker->last,"id"),"tail"))out->marker|=8;
    if(inert&&unique_marker(d,"inert")==inert&&single_text(inert,"Untouched"))out->marker|=16;
    return 1;
}
void observe_transcript(const unsigned char *buf,const ObserverInput *in,ObserverResult *out){
    if(!pinned(in,buf)){out->status=OBS_UNPINNED;return;}
    Cursor c={buf,in->bytes};
    Asset a[MAX_ASSETS]={0};
    Document *d=NULL;
    out->status=OBS_MALFORMED;
    for(guint i=0;i<in->count;i++){
        if(!asset(&c,&a[i],i))goto done;
        for(guint j=0;j<i;j++)if(!strcmp(a[i].address,a[j].address))goto done;
    }
    if(c.left)goto done;
    Response *r=&a[0].response;
    out->status=OBS_POLICY;
    if(strcmp(r->mime,"text/html")||!classic_policy(r->csp))goto done;
    /* The markup scanner runs directly because this entire process is
     * already restricted. URL, policy and origin remain those of the HTTPS
     * fixture. No descendant process is spawned. */
    d=parse_mode(r->url,g_bytes_get_data(r->body,NULL),a[0].length,FALSE,r->csp,FALSE,NULL,NULL);
    if(!classic_document(d,r))goto done;
    stage(d,a,in->count,out);
    out->status=out->accepted&&!apply_scripts(d,out)?OBS_REJECTED:OBS_OK;
done:
    free_document(d);
    for(guint i=0;i<in->count;i++){
        g_free(a[i].address);g_free(a[i].mime);g_free(a[i].policy);
        g_clear_pointer(&a[i].response.body,g_bytes_unref);
    }
}
