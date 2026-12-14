/* Disposable document-only delivery. Host parsing, JS and validated
 * mutation commits are already behind seccomp and the namespace boundary.
 * Exact document origins are provided by the test plan, never by JS.
 * No output contains strings, input content, console or addresses. */
#include "src/dom.c"
#include "tests/observer/observe.h"
ObserverResult *trial_metrics;
#ifdef LILT_SCAN_FRAME
#undef LILT_ENTRY_FRAME
#include "src/url_core.h"
#endif
#ifdef LILT_SEALED_STILL
#include "src/url_core.h"
/* This binary contains no script session creation, wire encoder or
 * runtime. A session in this image is an invalid internal state. */
gboolean enable_local_scripts=FALSE;
void scripts_close(Document *d){if(d&&d->session)abort();}
#else
#include "src/scripts.c"
#endif
#include "src/classic_policy.h"
#include "tests/observer/observe.h"
#if defined(LILT_PINNED_SESSION)
#include "session.h"
#elif defined(LILT_PINNED_PAINT)
#include "paint.h"
#elif defined(LILT_OFFLINE_SURFACE)
#include "screen/offline/compose.h"
#else
#include "targets.h"
#endif

/* For this standalone test, no script obtained from an untrusted string
 * sink is ever supported. Parser-supplied static scripts require an
 * effective, document-level nonce. Even a permissive unsafe-inline token
 * cannot authorize an unmarked source. Policy-bearing metadata can only
 * narrow the host's entry capability. No navigation or subresource APIs. */
static int entry_policy(const char *policy,const char *nonce){
    if(!policy||!*policy||strlen(policy)>16384)return 0;
    g_auto(GStrv) layers=g_strsplit(policy,",",17);
    guint authorized=0;
    if(nonce&&(!*nonce||strlen(nonce)>=1024))return 0;
    g_autofree char *asked=nonce?g_strdup_printf("'nonce-%s'",nonce):NULL;
    for(guint i=0;layers[i];i++){
        if(i==16)return 0;
        guint lists=0,defaults=0,nonces=0,matched=0,strict=0;
        g_auto(GStrv) dirs=g_strsplit(layers[i],";",-1);
        for(guint j=0;dirs[j];j++){
            char *line=g_strstrip(dirs[j]);if(!*line)continue;
            g_auto(GStrv) words=g_strsplit_set(line," \t\r\n\f",-1);
            if(!g_ascii_strcasecmp(words[0],"sandbox")||!g_ascii_strcasecmp(words[0],"script-src-elem")||
               !g_ascii_strcasecmp(words[0],"require-sri-for"))return 0;
            /* Refuse ambiguous fallbacks. A strict-dynamic default cannot be
             * justified by an unsafe-inline fallback in our subset. */
            if(!g_ascii_strcasecmp(words[0],"default-src")){
                if(defaults++)return 0;
                for(unsigned k=1;words[k];k++)if(!g_ascii_strcasecmp(words[k],"'strict-dynamic'"))return 0;
            }
            if(g_ascii_strcasecmp(words[0],"script-src"))continue;
            lists++;
            for(unsigned k=1;words[k];k++){
                if(!g_ascii_strcasecmp(words[k],"'strict-dynamic'"))strict=1;
                if(!g_ascii_strncasecmp(words[k],"'nonce-",7)&&classic_digest(words[k])){
                    nonces++;
                    if(asked&&!strcmp(words[k],asked))matched++;
                }
            }
        }
        if(lists>1||(strict&&!nonces)||(asked&&nonces&&!matched))return 0;
        if(nonces)authorized++;
    }
    /* policy_inline() intersects all applicable source lists independently. */
    return authorized>0;
}

static unsigned document_issue(Document *d,const Response *r){
    if(!d)return 1;
    if(d->truncated)return 2;
    if(d->policy_incomplete)return 3;
    if(!d->origin.document_id||!origin_allows(&d->origin,r->url))return 4;
    if(!d->base||!origin_allows(&d->origin,d->base))return 5;
    unsigned bases=0;
    if(g_ascii_strcasecmp(r->mime,"text/html"))return 6;
    for(guint j=0;j<d->nodes->len;j++){
        Node *n=g_ptr_array_index(d->nodes,j);
        if(template_content(n))continue;
        if(tag(n,"base")&&field_has(n,"href")){
            g_autofree char *base=resolve_url(d->url,attr(n,"href"));
            if(++bases>1||!base||!origin_allows(&d->origin,base)||
               !policy_url(d,CSP_BASE,base)||strcmp(d->base,base))return 7;
        }
        if(tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"content-security-policy")&&
           !classic_policy(attr(n,"content")))return 8;
    }
    return 0;
}
#if defined(LILT_ADMISSION_ONLY)
#include "screen/offline/admission.h"
#else
#define TRACK(category) ((void)0)
#define HOLD(category) ((void)0)
#endif
#ifdef LILT_SEALED_STILL
#include "screen/offline/still.h"
#else
#if defined(LILT_SCAN_FRAME)||defined(LILT_BUNDLE_FRAME)
#include "static.h"
#endif
#ifdef LILT_BUNDLE_FRAME
#include "catalog.h"
#endif
#endif
#ifdef LILT_PARTIAL_SURFACE
#include "screen/offline/selection.h"
#endif
#ifdef LILT_SCAN_FRAME
/* No QuickJS linked into this discovery process. Return at most seven
 * after-open-tag offsets, never a URL from a worker-owned string. Each
 * offset is a pointer into one document whose digest the caller already owns. */
static void discover(Document *d,const char *policy,ObserverResult *out){
    out->status=OBS_OK;
    for(guint j=0;j<d->nodes->len;j++){
        Node *n=g_ptr_array_index(d->nodes,j);
        if(!tag(n,"script")||template_content(n)||!field_has(n,"src"))continue;
        if(out->candidates==SCRIPT_LIMIT){out->status=OBS_REJECTED;return;}
        out->candidates++;
        unsigned reason=0;
        g_autofree char *url=entry_source(d,n,policy,&reason);
        if(field_has(n,"nomodule"))reason=OMIT_NOMODULE;
        if(*attr(n,"type")&&!classic_mime(attr(n,"type")))reason=OMIT_TYPE;
        if(!url||reason){
            if(!out->marker)out->marker=reason;
            out->denied++;continue;
        }
        if(out->accepted==7){out->missing++;continue;}
        out->open_end[out->accepted++]=n->raw_offset;
    }
}
#elif defined(LILT_SOURCE_ONLY_FRAME)
#include "inventory.h"
#elif defined(LILT_ADMISSION_ONLY) || defined(LILT_SEALED_STILL)
/* No call to run_realm is compiled or linked. */
#else
#ifdef LILT_OFFLINE_SURFACE
static int run_page(Document *d,ObserverResult *out,unsigned states){
#else
static int run_page(Document *d,ObserverResult *out){
#endif
    g_autoptr(GArray) programs=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=programs};
    g_autofree ScriptPage *p=g_new0(ScriptPage,1);
#if defined(LILT_PINNED_PAINT) || defined(LILT_PINNED_SESSION) || defined(LILT_OFFLINE_SURFACE)
    d->viewport_w=PAINT_WIDTH;d->viewport_h=PAINT_HEIGHT;
#endif
#ifdef LILT_OFFLINE_SURFACE
    if(!collect_page(d,p,&set)||p->scripts!=out->accepted+states||!wire_seal(p,FRAME_DOCUMENT,0))return 0;
#else
    if(!collect_page(d,p,&set)||p->scripts!=out->accepted||!wire_seal(p,FRAME_DOCUMENT,0))return 0;
#endif
#ifdef LILT_PINNED_PAINT
    if(!pinned_frame(d,PRE_DISPATCH))return 0;
    save_geometry(d,p);
#elif defined(LILT_OFFLINE_SURFACE)
    if(!compose_frame(d,0))return 0;
    save_geometry(d,p);
#endif
    Node *nodes[NODES]={0};
    for(unsigned i=0;i<p->count;i++)nodes[i]=g_ptr_array_index(d->nodes,p->nodes[i].index);
#ifdef LILT_PINNED_SESSION
    return run_session(d,p,nodes,&set,out);
#else
    ScriptPage *r=NULL;
    out->entry_nodes=p->count;
    out->marker|=1;
#ifdef LILT_BOUND_SURFACE
    if(!timely(&active_seal))return 0;
#endif
    if(!run_realm(p,(const ProgramInfo *)programs->data,set.text,&r)||
       !wire_identify(r,FRAME_INITIAL,p->document_id,0))return 0;
    out->marker|=2;
    out->faults=r->faults;
    for(unsigned i=0;i<r->count;i++){
        const JNode *node=&r->nodes[i];
        if(i>=p->count||memcmp(node,&p->nodes[i],sizeof *node))out->mutations++;
    }
    if(r->media_action||r->media_seek_us)return 0;
    if(!apply_page(d,p,r,nodes,NULL,NULL)){
        if(out->commit_stage==8){
            static const char *const kinds[]={"link","img","source","meta","noscript","script",
              "svg","canvas","input","form","audio","track","iframe","head","object","picture"};
            for(unsigned i=p->count;i<r->count;i++){
                const JNode *n=&r->nodes[i];
                if(!valid(n->name,sizeof n->name)||allowed_name(n->name))continue;
                for(unsigned j=0;j<G_N_ELEMENTS(kinds);j++)if(!strcmp(n->name,kinds[j])){
                    out->commit_stage=12+j;break;
                }
                break;
            }
        }
        return 0;
    }
    out->commit_stage=0;
    out->marker|=4;
    if(r->count!=p->count||g_strcmp0(r->title,p->title))out->marker|=8;
#ifdef LILT_PINNED_PAINT
    /* PRE_DISPATCH and POST_COMMIT verify every RGB pixel independently.
     * Keep the output ABI: only the success bit can cross this boundary. */
    if(out->faults||out->mutations!=1||g_strcmp0(d->title,"Paint committed")||
       !pinned_frame(d,POST_COMMIT))return 0;
    out->marker|=16;
#elif defined(LILT_OFFLINE_SURFACE)
    if(!compose_frame(d,1))return 0;
#endif
    for(Node *n=d->body?d->body->first:NULL;n;n=n->next){
        if(!tag(n,"div")||strcmp(attr(n,"id"),"marker"))continue;
        if(n->first&&n->first==n->last&&tag(n->first,"#text")&&
           !g_strcmp0(n->first->text,"Ready")&&!strcmp(d->title,"Rendered"))out->marker|=16;
    }
    return 1;
#endif
}

#endif
void observe_transcript(const unsigned char *buf,const ObserverInput *in,ObserverResult *out){
    (void)inline_source;
    (void)classic_source; /* no external catalog in the first gate */
    trial_metrics=out;
    guint32 meta[6];
    out->status=OBS_MALFORMED;
#if defined(LILT_ADMISSION_ONLY) || defined(LILT_SEALED_STILL)
    if(!compatible(*in)||!envelope(*in,buf)){out->status=OBS_UNPINNED;return;}
#endif
    if(!in->count||in->count>MAX_ASSETS||in->bytes<sizeof meta)return;
#ifndef LILT_BUNDLE_FRAME
    if(in->count!=1)return;
#endif
#ifdef LILT_PINNED_SESSION
    if(!session_pinned(buf,in)){out->status=OBS_UNPINNED;return;}
#endif
#ifdef LILT_PINNED_PAINT
    if(!pinned_input(buf,in->bytes)){out->status=OBS_UNPINNED;return;}
#endif
    memcpy(meta,buf,sizeof meta);buf+=sizeof meta;
    if(meta[0]!=200||meta[1]!=0||!meta[2]||meta[2]>=128||meta[3]!=9||
       meta[4]>16384||!meta[5]||meta[5]>2u*1024*1024)return;
    gsize primary=sizeof meta+meta[2]+meta[3]+meta[4]+meta[5];
    if(primary>in->bytes||!g_utf8_validate((const char *)buf,meta[2],NULL)||
       !g_utf8_validate((const char *)buf+meta[2]+meta[3],meta[4],NULL)||
       !g_utf8_validate((const char *)buf+meta[2]+meta[3]+meta[4],meta[5],NULL))return;
#if defined(LILT_BUNDLE_FRAME) && !defined(LILT_SEALED_STILL)
    Catalog catalog={.next=buf+(primary-sizeof meta),.left=in->bytes-primary,.remaining=in->count-1};
#else
    if(primary!=in->bytes)return;
#endif
    g_autofree char *url=g_strndup((const char *)buf,meta[2]);buf+=meta[2];
    if(memcmp(buf,"text/html",9))return;
    buf+=9;
    g_autofree char *policy=g_strndup((const char *)buf,meta[4]);buf+=meta[4];
    gboolean fixture=!strcmp(url,"https://lilt.invalid/lesson");
    out->status=OBS_UNPINNED;
#if defined(LILT_PINNED_PAINT) || defined(LILT_PINNED_SESSION)
    if(!fixture)return;
#elif defined(LILT_WATCH_METADATA) || defined(LILT_SEALED_STILL) || defined(LILT_BOUND_SURFACE)
    if(strcmp(url,INERT_PAGE))return;
#elif defined(LILT_OFFLINE_SURFACE)
    if(strcmp(url,"https://lilt.invalid/manual"))return;
#else
    if(!fixture&&strcmp("https://lilt.invalid/manual",url)&&strcmp(pages[0],url)&&strcmp(pages[1],url))return;
#endif
    g_autoptr(GBytes) body=g_bytes_new_static(buf,meta[5]);
    Response r={.url=url,.mime="text/html",.csp=policy,.body=body,.status=200};
    out->status=OBS_POLICY;
    Document *d=parse_mode(url,(const char *)buf,meta[5],FALSE,policy,FALSE,NULL,NULL);
    unsigned why=document_issue(d,&r);
    if(!why&&(fixture?!classic_document(d,&r):!entry_policy(policy,NULL)))why=9;
    if(why){out->marker=fixture?0:why;goto done;}
#ifdef LILT_SEALED_STILL
    out->status=still_frame(d,meta[5])?OBS_OK:OBS_REJECTED;
done:
    (void)0;
#elif defined(LILT_SCAN_FRAME)
    discover(d,policy,out);
done:
#else
#ifdef LILT_OFFLINE_SURFACE
    unsigned states=0,state_bytes=0;
#endif
    for(guint j=0;j<d->nodes->len;j++){
        Node *n=g_ptr_array_index(d->nodes,j);
        if(!tag(n,"script")||template_content(n))continue;
#ifdef LILT_OFFLINE_SURFACE
        if(out->candidates+states==SCRIPT_LIMIT){HOLD(A_SLOTS);goto done;}
        if(state_type(attr(n,"type"))){
            /* Raw text, not JS, entities, a URL or an implicit JSON.parse.
             * Preserve invalid JSON too; only the page can interpret it. */
            if(field_has(n,"src")||field_has(n,"nomodule")||!n->raw_offset||
               n->raw_offset>meta[5]||n->raw_length>meta[5]-n->raw_offset||
               n->raw_length>STATE_ITEM||n->raw_length>STATE_TOTAL-state_bytes){
                HOLD(A_BAD_STATE);goto done;
            }
            n->script=g_strndup((const char *)buf+n->raw_offset,n->raw_length);
            TRACK(A_STATE);
            states++;state_bytes+=n->raw_length;
            continue;
        }
#else
        if(out->candidates==SCRIPT_LIMIT)goto done;
#endif
        out->candidates++;
        if(field_has(n,"nomodule")||(*attr(n,"type")&&!classic_mime(attr(n,"type")))){
            TRACK(!g_ascii_strcasecmp(attr(n,"type"),"module")?A_MODULE:A_TYPE);
            out->denied++;continue;
        }
        if(field_has(n,"src")){
#ifdef LILT_BUNDLE_FRAME
            unsigned reason=0;
            g_autofree char *remote=entry_source(d,n,policy,&reason);
            if(!remote){
                TRACK(reason==OMIT_NONCE||reason==OMIT_LAYER||reason==OMIT_META||
                      reason==OMIT_CREDENTIAL?A_POLICY:A_URL);
                out->denied++;continue;
            }
            if(!catalog.remaining){out->missing++;continue;}
            if(!accept_source(d,n,remote,&catalog)){
                TRACK(A_RESOURCE);HOLD(A_CATALOG);
                out->denied++;out->status=OBS_REJECTED;goto done;
            }
            out->accepted++;continue;
#else
            /* This gate intentionally has NO subresource channel. */
            out->missing++;continue;
#endif
        }
        if(!entry_policy(policy,attr(n,"nonce"))){
            TRACK(n->raw_length?A_POLICY:A_EMPTY);
            out->denied++;continue;
        }
        n->script=inline_source(d,&r,n,PROGRAM);
        if(!n->script){
            TRACK(!n->raw_length?A_EMPTY:field_has(n,"integrity")?A_INLINE:A_POLICY);
            out->denied++;
        }else out->accepted++;
    }
#ifdef LILT_BUNDLE_FRAME
    if(catalog.left||catalog.remaining){HOLD(A_CATALOG);out->status=OBS_REJECTED;goto done;}
#endif
    out->status=OBS_OK;
#ifdef LILT_SOURCE_ONLY_FRAME
    if(!out->accepted||!inventory(d,out))out->status=OBS_REJECTED;
done:
    (void)0;
#elif defined(LILT_ADMISSION_ONLY)
    if(out->missing||out->denied||out->candidates!=out->accepted)HOLD(A_DENIAL);
    else if(out->accepted&&!admission_wire(d,out,states))HOLD(A_WIRE);
    else out->marker=A_APPROVED;
done:
    if(d)admission_finish(d,out);
#else
#ifdef LILT_PARTIAL_SURFACE
    /* Only the separate controlled partial-source profile may select
     * independently admitted siblings. It cannot turn errors parsing
     * a supplied asset into a missing resource or skip an extra record. */
    if(!selection_complete(d,out,states,&r,policy)||!run_page(d,out,states))
        out->status=OBS_REJECTED;
#elif defined(LILT_OFFLINE_SURFACE)
    /* Never show a partial acquisition as an accepted document. Keep
     * static pages, committed JS changes and script faults distinguishable. */
    if(out->missing||out->denied||out->candidates!=out->accepted)out->status=OBS_REJECTED;
    else if(!out->accepted){
        d->viewport_w=PAINT_WIDTH;d->viewport_h=PAINT_HEIGHT;
        if(!compose_frame(d,0))out->status=OBS_REJECTED;
    }else if(!run_page(d,out,states))out->status=OBS_REJECTED;
#else
    if(out->accepted&&!run_page(d,out))out->status=OBS_REJECTED;
#endif
done:
    if(d&&out->status==OBS_OK){
        for(guint j=0;j<d->nodes->len;j++){
            Node *node=g_ptr_array_index(d->nodes,j),*at=node;
            unsigned depth=0;
            while(at&&at!=d->root&&depth++<=LILT_MAX_DEPTH)at=at->parent;
            if(at!=d->root||template_content(node))continue;
            if(tag(node,"video"))out->video_nodes++;
            if(tag(node,"a")&&*attr(node,"href"))out->link_nodes++;
        }
    }
#endif
#endif
    free_document(d);
}
