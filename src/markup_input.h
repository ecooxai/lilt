#ifndef LILT_MARKUP_INPUT_H
#define LILT_MARKUP_INPUT_H
#include "markup_scan.h"
#include "resource_budget.h"
#include "worker_io.h"
static void markup_free(Markup *m){
    free(m->parts);free(m->fields);
}
static int mark_aligned(const char *s,unsigned i){
    return ((unsigned char)s[i]&0xc0)!=0x80;
}
/* Treat the worker as untrusted. Only forward, non-overlapping UTF-8 spans
 * of the validated parent buffer are accepted. No object IDs or pointers. */
static gboolean validate_markup(const Markup *m,const char *s,unsigned len){
    const MarkHeader *h=&m->h;
    unsigned pos=0,fields=0;
    g_autofree uint8_t *depth=g_try_malloc0((size_t)h->parts+4);if(!depth)return FALSE;
    depth[1]=1;depth[2]=2;depth[3]=2;
    for(unsigned i=0;i<h->parts;i++){
        const MarkPart *p=&m->parts[i];
        if(p->start!=pos||p->after<=pos||p->after>p->stop||p->stop>len||
           p->count>MARKUP_FIELDS||p->first!=fields||p->count>h->fields-fields||
           !mark_aligned(s,p->after)||!mark_aligned(s,p->stop))return FALSE;
        if(p->parent!=UINT32_MAX){
            if((p->type!=M_START&&p->type!=M_TEXT)||p->parent<2||p->parent>=4+i||
               !depth[p->parent]||depth[p->parent]>=MARKUP_DEPTH)return FALSE;
        }
        if(p->type==M_TEXT||p->type==M_SKIP){
            if(p->name_len||p->count||p->self||p->after!=p->stop)return FALSE;
            if(p->type==M_SKIP&&s[pos]!='<')return FALSE;
        }else{
            if((p->type!=M_START&&p->type!=M_END)||s[pos]!='<'||p->self>1)return FALSE;
            unsigned off=pos+(p->type==M_END?2:1);
            if(!p->name_len||p->name_len>MARKUP_TAG||off+p->name_len>p->after)return FALSE;
            for(unsigned k=0;k<p->name_len;k++)if(!mark_name(s[off+k]))return FALSE;
            if(p->type==M_END&&(s[pos+1]!='/'||p->count||p->self||p->after!=p->stop))return FALSE;
            gboolean structural=token_name_is(s+off,p->name_len,"html")||
                token_name_is(s+off,p->name_len,"head")||token_name_is(s+off,p->name_len,"body");
            if(p->type==M_START){
                if(structural!=(p->parent==UINT32_MAX))return FALSE;
                if(!structural)depth[4+i]=depth[p->parent]+1;
            }
            if(p->stop!=p->after&&
               !token_name_is(s+off,p->name_len,"script")&&!token_name_is(s+off,p->name_len,"style")&&
               !token_name_is(s+off,p->name_len,"title")&&!token_name_is(s+off,p->name_len,"textarea"))return FALSE;
            unsigned last=off+p->name_len;
            for(unsigned j=0;j<p->count;j++){
                const MarkAttr *a=&m->fields[fields++];
                if(a->start<last||a->start>=p->after||!a->key||a->key>MARKUP_NAME||
                   a->offset<a->start+a->key||a->offset>p->after||a->length>MARKUP_VALUE||
                   a->length>p->after-a->offset||!mark_aligned(s,a->offset)||
                   !mark_aligned(s,a->offset+a->length))return FALSE;
                for(unsigned k=0;k<a->key;k++)if(!mark_name(s[a->start+k]))return FALSE;
                last=a->offset+a->length;
            }
        }
        pos=p->stop;
    }
    return fields==h->fields&&(pos==len||(h->flags&M_TRUNCATED));
}
static gboolean markup_remote(Markup *m,const char *s,uint32_t length,GCancellable *parent){
    if(g_cancellable_is_cancelled(parent))return FALSE;
    g_autoptr(GSubprocess) proc=local_worker("lilt-markup",NULL);if(!proc)return FALSE;
    MarkRequest q={MARKUP_ABI,length};
    MarkReady ready={0};MarkHeader *h=&m->h;
    ResourceBudget limit;
    budget_start(&limit,parent,1500*G_TIME_SPAN_MILLISECOND,1,1);
    GCancellable *c=limit.cancel;
    gboolean ok=read_worker(proc,&ready,sizeof ready,c)&&ready.abi==MARKUP_ABI&&
        ready.bytes==MARKUP_LIMIT&&ready.parts==MARKUP_PARTS&&ready.fields==MARKUP_ATTRS&&
        write_pipe(proc,&q,sizeof q,c)&&(!length||write_pipe(proc,s,length,c));
    g_output_stream_close(g_subprocess_get_stdin_pipe(proc),NULL,NULL);
    if(ok)ok=read_worker(proc,h,sizeof *h,c)&&h->abi==MARKUP_ABI&&h->bytes==length&&
        h->parts<=MARKUP_PARTS&&h->parts<=length&&h->fields<=MARKUP_ATTRS&&
        h->fields<=length&&!(h->flags&~(M_INCOMPLETE|M_TRUNCATED));
    if(ok){
        if(h->parts)m->parts=calloc(h->parts,sizeof *m->parts);
        if(h->fields)m->fields=calloc(h->fields,sizeof *m->fields);
        guint8 tail;
        ok=(!h->parts||(m->parts&&read_worker(proc,m->parts,sizeof *m->parts*h->parts,c)))&&
           (!h->fields||(m->fields&&read_worker(proc,m->fields,sizeof *m->fields*h->fields,c)))&&
           g_input_stream_read(g_subprocess_get_stdout_pipe(proc),&tail,1,c,NULL)==0&&
           g_subprocess_wait_check(proc,c,NULL);
    }
    if(!budget_finish(&limit))ok=FALSE;
    if(!ok)g_subprocess_force_exit(proc);
    return ok;
}
#endif
