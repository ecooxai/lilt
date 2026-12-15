/* One immutable field envelope. No per-document pin, authored slot list,
 * expected tag count, external response, script engine, parser subprocess,
 * frame, or resource acquisition path. Only aggregate numbers can leave. */
#define _GNU_SOURCE
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include "src/dom.c"
#include "src/url_core.h"
#include "src/classic_policy.h"
#include "src/program_plan.h"
#include "tests/isolated/path.h"
#include "wire.h"
#if !defined(LILT_SEALED_STILL) || !defined(LILT_NOMINATION_ONLY) || !defined(LILT_ENTRY_FRAME)
#error Document parser only
#endif
_Static_assert(PROGRAM==(4<<20)&&SCRIPT_LIMIT==96&&(unsigned)MAX_TRANSCRIPT==CAP,"document budgets");
gboolean enable_local_scripts=FALSE;
void scripts_close(Document *d){if(d&&d->session)abort();}
extern int inventory_grammar(const char *,Report *);
extern int inventory_profile(const char *const *,unsigned,const char *,Report *);
enum { K_INLINE=1,K_EXTERNAL,K_OTHER };
enum { TYPE=1,NO_NONCE,PROFILE,INLINE_POLICY,METADATA };
typedef struct {
    const char *value[FIELDS];
    size_t bytes;
    LiltProgramPlan known;
} Inventory;
static int add_policy(Inventory *inv,const char *s,Report *out){
    unsigned index=out->fields+out->meta;
    if(index>=FIELDS||!s||!*s||strlen(s)+(index?2u:0)>FIELD_BYTES-inv->bytes||
       !inventory_grammar(s,out))return 0;
    inv->bytes+=strlen(s)+(index?2u:0);
    inv->value[index]=s;
    return 1;
}
static void first(Report *r,unsigned kind,unsigned issue){
    if(r->first_failure)return;
    r->first_failure=r->slots;r->first_kind=kind;r->first_issue=issue;
}
/* Path shape only: no MIME, integrity, capability or size is inferred. */
static void path_shape(const Document *doc,const char *src,Report *r){
    const char *path=src;
    if(g_str_has_prefix(path,doc->origin.tuple))path+=strlen(doc->origin.tuple);
    if(*path!='/'||path[1]=='/'||!path[1]||strlen(path)>420||strpbrk(path,"?#")){
        r->uncatalogued++;return;
    }
    const char *part=path+1;
    for(const char *s=part;;s++){
        if(!*s||*s=='/'){
            size_t n=(size_t)(s-part);
            if(!n||(n==1&&*part=='.')||(n==2&&!memcmp(part,"..",2))){r->uncatalogued++;return;}
            if(!*s)break;
            part=s+1;
        }else if(!g_ascii_isalnum(*s)&&!strchr("-_=.~+",*s)){r->uncatalogued++;return;}
    }
    g_autofree char *expected=g_strconcat(doc->origin.tuple,path,NULL);
    g_autofree char *resolved=resolve_url(doc->base,src);
    if(!resolved||strcmp(expected,resolved)||!origin_allows(&doc->origin,resolved))r->uncatalogued++;
    else if(static_path(path))r->js_paths++;
    else r->non_suffix++;
}
static unsigned slot(Inventory *inv,Report *r,const Document *doc,const Node *node,const char *html){
    if(r->slots>=SCRIPT_LIMIT)return OVER_CAPACITY;
    r->slots++;
    const char *type=attr(node,"type"),*nonce=attr(node,"nonce");
    int external=field_has(node,"src");
    size_t n=node->raw_length;
    if(!external&&state_type(type)){
        if(!plan_script(&inv->known,n,1,0))return OVER_CAPACITY;
        r->data++;return REVIEWED;
    }
    if((*type&&!classic_mime(type))||field_has(node,"nomodule")){
        first(r,K_OTHER,TYPE);r->other++;return REVIEWED;
    }
    unsigned kind=external?K_EXTERNAL:K_INLINE;
    if(external){
        if(++r->external>7)return OVER_CAPACITY;
        path_shape(doc,attr(node,"src"),r);
        const char *cors=attr(node,"crossorigin");
        if((*cors&&g_ascii_strcasecmp(cors,"anonymous"))||n||
           (field_has(node,"async")&&field_has(node,"defer")))first(r,kind,METADATA);
    }else{
        r->inline_count++;
        if(!n){first(r,kind,METADATA);return REVIEWED;}
        if(!plan_script(&inv->known,n,0,0))return OVER_CAPACITY;
        if(field_has(node,"integrity"))first(r,kind,METADATA);
    }
    if(!*nonce)first(r,kind,NO_NONCE);
    else if(!inventory_profile(inv->value,r->fields+r->meta,nonce,r))first(r,kind,PROFILE);
    else if(!external){
        g_autofree char *body=g_strndup(html+node->raw_offset,n);
        if(!policy_inline(doc,CSP_SCRIPT_ELEM,node,body))first(r,kind,INLINE_POLICY);
    }
    return REVIEWED;
}
static unsigned skip_text(Document *d,unsigned cursor){
    while(cursor<d->nodes->len&&tag(g_ptr_array_index(d->nodes,cursor),"#text"))cursor++;
    return cursor;
}
static unsigned examine(Inventory *inv,Report *r,Document *d,const Markup *m,const char *html,size_t len){
    if(!d||d->truncated||d->policy_incomplete||!d->origin.document_id||!d->policy||
       d->nodes->len<4||!origin_allows(&d->origin,d->url)||d->session||m->h.flags)return BAD_PARSE;
    g_autofree Node **seen=g_new0(Node *,m->h.parts+4);
    for(unsigned i=0;i<4;i++)seen[i]=g_ptr_array_index(d->nodes,i);
    unsigned cursor=4,bases=0;
    for(unsigned i=0;i<m->h.parts;i++){
        const MarkPart *p=m->parts+i;
        if(p->type!=M_START)continue;
        g_autofree char *name=g_ascii_strdown(html+p->start+1,p->name_len);
        Node *node=NULL;
        if(p->parent==UINT32_MAX){
            if(!among(name,"head body html"))return BAD_STRUCTURE;
            node=!strcmp(name,"html")?seen[1]:!strcmp(name,"head")?seen[2]:seen[3];
        }else{
            cursor=skip_text(d,cursor);
            if(cursor>=d->nodes->len||p->parent>=i+4)return BAD_STRUCTURE;
            node=g_ptr_array_index(d->nodes,cursor++);
            if(!node->parent||node->parent!=seen[p->parent]||!tag(node,name))return BAD_STRUCTURE;
        }
        seen[4+i]=node;
        if(template_content(node))continue;
        if(tag(node,"base")&&field_has(node,"href")){
            g_autofree char *base=resolve_url(d->url,attr(node,"href"));
            if(r->slots||bases++||!base||!origin_allows(&d->origin,base)||strcmp(d->base,base)||
               !policy_url(d,CSP_BASE,base))return BAD_STRUCTURE;
        }
        int meta=tag(node,"meta")&&!g_ascii_strcasecmp(attr(node,"http-equiv"),"content-security-policy");
        if(!meta&&!tag(node,"script")&&!tag(node,"base"))continue;
        if((node->attr?g_hash_table_size(node->attr):0)!=p->count)return BAD_STRUCTURE;
        for(unsigned k=0;k<p->count;k++){
            const MarkAttr *a=&m->fields[p->first+k];
            g_autofree char *key=g_ascii_strdown(html+a->start,a->key);
            const char *value=attr(node,key);
            if(!field_has(node,key)||strlen(value)!=a->length||memcmp(value,html+a->offset,a->length))return BAD_STRUCTURE;
        }
        if(tag(node,"base"))continue;
        if(meta){
            if(r->slots||node->parent!=seen[2]||!add_policy(inv,attr(node,"content"),r))return BAD_STRUCTURE;
            r->meta++;continue;
        }
        if(p->self||p->after!=node->raw_offset||p->stop<p->after||p->stop>len||len-p->stop<9||
           g_ascii_strncasecmp(html+p->stop,"</script>",9)||p->stop-p->after!=node->raw_length||
           node->script||node->script_url)return BAD_STRUCTURE;
        unsigned status=slot(inv,r,d,node,html);
        if(status)return status;
    }
    if(skip_text(d,cursor)!=d->nodes->len)return BAD_STRUCTURE;
    r->state_bytes=inv->known.state_bytes;r->known_bytes=inv->known.extent[1];
    if(!r->slots||r->slots==r->data)return NO_SCRIPTS;
    if(r->first_failure)return r->first_issue==TYPE||r->first_issue==METADATA?
                                      UNSUPPORTED_SCRIPT:UNSUPPORTED_POLICY;
    return REVIEWED;
}
typedef struct {const unsigned char *p;size_t left;} Body;
static char *field(Body *b,size_t length,size_t limit){
    if(!length||length>b->left||length>limit||!g_utf8_validate((const char *)b->p,length,NULL))return NULL;
    char *s=g_strndup((const char *)b->p,length);b->p+=length;b->left-=length;return s;
}
static unsigned inspect(unsigned char *mem,const Envelope *e,Report *r){
    unsigned char dig[DIGEST];
    if(!checksum(mem,e->total-DIGEST,dig)||memcmp(dig,mem+e->total-DIGEST,DIGEST)||
       e->reserved||e->http!=H11||e->status!=200||!e->count||e->count>FIELDS)return BAD_ENVELOPE;
    Body b={mem+sizeof *e,e->total-sizeof *e-DIGEST};
    g_autofree char *address=document_address(e->port),*url=field(&b,e->url,160);
    g_autofree char *ct=field(&b,e->ct,128),*cl=field(&b,e->cl,7),*te=field(&b,e->te,7);
    size_t expected=0;
    if(!address||g_strcmp0(url,address)||!exact_type(ct)||(e->cl&&!cl)||(e->te&&!te)||
       !frame_type(e->http,cl,te,&expected)||(expected&&expected!=e->body))return BAD_ENVELOPE;
    g_auto(GStrv) headers=g_new0(char *,FIELDS+1);
    Inventory inv={0};
    for(unsigned i=0;i<FIELDS;i++){
        if(i>=e->count){if(e->length[i])return BAD_ENVELOPE;continue;}
        headers[i]=field(&b,e->length[i],FIELD_BYTES);
        if(!add_policy(&inv,headers[i],r))return BAD_ENVELOPE;
        r->fields++;
    }
    g_autofree char *html=field(&b,e->body,CAP);
    if(!html||b.left)return BAD_ENVELOPE;
    g_autofree char *combined=g_strjoinv(", ",headers);
    Document *d=parse_mode(url,html,e->body,FALSE,combined,FALSE,NULL,NULL);
    Markup map={0};unsigned status=BAD_PARSE;
    if(d&&mark_parse(html,e->body,&map)&&validate_markup(&map,html,e->body))
        status=examine(&inv,r,d,&map,html,e->body);
    markup_free(&map);free_document(d);return status;
}
int main(int argc,char **argv){
    (void)argv;(void)inline_source;(void)classic_document;(void)classic_source;
    if(argc!=1||!restricted())return 2;
    uint32_t greeting[]={HELLO,1,CAP,sizeof(Report)};
    if(transfer(greeting,sizeof greeting,1))return 2;
    Lease session;
    Envelope e;
    if(transfer(&session,sizeof session,0)||transfer(&e,sizeof e,0)||!current_lease(&session)||
       e.id!=RESPONSE||memcmp(&e.lease,&session,sizeof session)||e.total<=sizeof e+DIGEST||e.total>CAP)return 3;
    unsigned char *mem=g_malloc(e.total),tail;
    memcpy(mem,&e,sizeof e);
    if(transfer(mem+sizeof e,e.total-sizeof e,0)||read(0,&tail,1)!=0||!current_lease(&session))return 3;
    Report r={0};
    unsigned status=inspect(mem,&e,&r);
    g_free(mem);
    if(status!=REVIEWED&&status!=UNSUPPORTED_SCRIPT&&status!=UNSUPPORTED_POLICY)memset(&r,0,sizeof r);
    r.magic=FINISH;r.status=status;r.external_bytes=UNKNOWN_SIZE;
    return !current_lease(&session)||transfer(&r,sizeof r,1)?4:0;
}
