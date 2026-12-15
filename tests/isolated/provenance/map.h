/* Rebuild the same complete catalog twice: before each asset grant and
 * again from the signed original response. The transport never trusts
 * this parser alone: a second lexical map of original bytes must agree. */
#ifndef LILT_PRIVATE_SINGLE_ARM
#error private single-arm owner only
#endif
#include "tests/isolated/path.h"
static Node *program[TX_ROWS];
static unsigned orders[TX_ROWS];
static const char *layers[TX_FIELDS];
static Catalog catalog;
static unsigned attributes(const char *body,const Markup *m,const MarkPart *p,Node *node,
                           unsigned *src,unsigned *length){
    if(p->self||p->after-p->start>4096||
       p->count!=(node->attr?g_hash_table_size(node->attr):0))return TX_MAPPING;
    for(unsigned j=0;j<p->count;j++){
        const MarkAttr *a=m->fields+p->first+j;
        g_autofree char *name=g_ascii_strdown(body+a->start,a->key);
        const char *value=attr(node,name);
        if(!field_has(node,name)||strlen(value)!=a->length||memcmp(value,body+a->offset,a->length)||
           strpbrk(value,"&<>\r\n"))return TX_MAPPING;
        if(!tag(node,"script"))continue;
        if(!among(name,"id src type nonce crossorigin integrity async defer"))return TX_SOURCE;
        if(!strcmp(name,"async")||!strcmp(name,"defer")){
            if(a->length||body[a->start+a->key]=='=')return TX_SOURCE;
        }else if(!a->offset||a->offset+a->length>=p->after||
            (body[a->offset-1]!='"'&&body[a->offset-1]!='\'')||
            body[a->offset-1]!=body[a->offset+a->length])return TX_SOURCE;
        if(!strcmp(name,"src")){*src=a->offset;*length=a->length;}
    }
    return TX_OK;
}
static unsigned claim(const Record *doc,const MarkPart *p,Node *n,
                      unsigned order,unsigned parent,unsigned src,unsigned length){
    Catalog *c=&catalog;
    if(c->slots>=TX_ROWS)return TX_BUDGET;
    unsigned k=c->slots;
    unsigned async=field_has(n,"async"),defer=field_has(n,"defer");
    int ext=field_has(n,"src"),data=state_type(attr(n,"type"));
    if(!n->parent||n->script||n->script_url||!n->raw_offset||n->raw_offset!=p->after||
       p->stop<p->after||n->raw_length!=p->stop-p->after||p->stop>doc->size||
       doc->size-p->stop<9||g_ascii_strncasecmp(doc->body+p->stop,"</script>",9)||
       (ext!=!!src)||(async&&defer)||(!ext&&(async||defer||field_has(n,"integrity")||
       field_has(n,"crossorigin")))||strlen(attr(n,"id"))>=128||
       strlen(attr(n,"integrity"))>=192||strlen(attr(n,"type"))>=96)return TX_SOURCE;
    if(data){
        if(ext||!n->raw_length||field_has(n,"nonce")||n->raw_length>STATE_ITEM)return TX_SOURCE;
        c->states++;
    }else{
        if(*attr(n,"type")&&!classic_mime(attr(n,"type")))return TX_SOURCE;
        TTProfile profile={0};
        if(!tt_compile(&profile,layers,c->fields+c->meta,attr(n,"nonce"))||
           !profile.active||!profile.required)return TX_POLICY;
        if(!c->layers){tt_profile=profile;c->layers=profile.layers;}
        else if(memcmp(&tt_profile,&profile,sizeof profile))return TX_POLICY;
    }
    if(ext){
        const char *path=attr(n,"src");
        if(n->raw_length||!static_path(path)||!test_route(path)||strlen(path)!=length||
           (field_has(n,"crossorigin")&&g_ascii_strcasecmp(attr(n,"crossorigin"),"anonymous"))||
           !*attr(n,"integrity"))return TX_SOURCE;
        if(c->assets>=TX_LIMIT)return TX_BUDGET;
        for(unsigned i=0;i<k;i++)if(c->map[i].src&&!strcmp(attr(program[i],"src"),path))return TX_SOURCE;
        g_autofree char *expected=g_strconcat(document->origin.tuple,path,NULL);
        g_autofree char *actual=resolve_url(document->base,path);
        if(!actual||strcmp(actual,expected)||!origin_allows(&document->origin,actual))return TX_SOURCE;
        c->assets++;
    }else{
        if(!n->raw_length||n->raw_length>=TX_PROGRAM-c->known)return TX_BUDGET;
        c->known+=1+n->raw_length;
        n->script=g_strndup(doc->body+p->after,n->raw_length);
        if(!data&&!policy_inline(document,CSP_SCRIPT_ELEM,n,n->script))return TX_POLICY;
    }
    unsigned role=data?SLOT_DATA:ext?(async?SLOT_ASYNC:defer?SLOT_DEFER:SLOT_UNIT):SLOT_INLINE;
    c->map[k]=(Original){k+1,p->start,p->after,p->stop,parent,role,src,length};
    program[k]=n;orders[k]=order;c->slots++;
    return TX_OK;
}
static unsigned inspect_map(const Record *doc,const Markup *m){
    Catalog *c=&catalog;
    if(!document||document->truncated||!document->origin.document_id||!document->policy||
       document->policy_incomplete||document->session||m->h.flags||document->nodes->len<4||
       document->capture_all||document->capture_allowed||strcmp(document->url,doc->url)||
       strcmp(document->base,doc->url)||!origin_allows(&document->origin,doc->url))return TX_FORMAT;
    c->fields=doc->count;
    memcpy(layers,doc->fields,c->fields*sizeof *layers);
    unsigned cursor=4,data_bytes=0;
    g_autofree Node **seen=g_new0(Node *,m->h.parts+4);
    for(unsigned i=0;i<4;i++)seen[i]=g_ptr_array_index(document->nodes,i);
    for(unsigned i=0;i<m->h.parts;i++){
        const MarkPart *p=m->parts+i;
        if(p->type!=M_START)continue;
        g_autofree char *name=g_ascii_strdown(doc->body+p->start+1,p->name_len);
        Node *n=NULL;
        if(p->parent==UINT32_MAX){
            if(!among(name,"head body html"))return TX_FORMAT;
            n=!strcmp(name,"html")?seen[1]:!strcmp(name,"head")?seen[2]:seen[3];
        }else{
            while(cursor<document->nodes->len&&tag(g_ptr_array_index(document->nodes,cursor),"#text"))cursor++;
            if(cursor>=document->nodes->len||p->parent>=i+4)return TX_MAPPING;
            n=g_ptr_array_index(document->nodes,cursor++);
            if(!n->parent||n->parent!=seen[p->parent]||!tag(n,name))return TX_MAPPING;
        }
        seen[4+i]=n;
        if(tag(n,"base")||tag(n,"template")||template_content(n))return TX_FORMAT;
        if(tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"refresh"))return TX_FORMAT;
        int meta=tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"content-security-policy");
        if(!meta&&!tag(n,"script"))continue;
        unsigned src=0,length=0;
        c->first=c->slots+1;
        unsigned err=attributes(doc->body,m,p,n,&src,&length);
        if(err)return err;
        if(meta){
            if(c->slots||n->parent!=seen[2]||c->fields+c->meta>=TX_FIELDS)return TX_POLICY;
            layers[c->fields+c->meta++]=attr(n,"content");
        }else{
            if(p->parent==UINT32_MAX||p->parent==0||p->parent==1)return TX_FORMAT;
            unsigned owner=n->parent==seen[2]?UINT32_MAX:n->parent==seen[3]?UINT32_MAX-1:
                           p->parent>=4?m->parts[p->parent-4].start:0;
            err=claim(doc,p,n,cursor,owner,src,length);
            if(err)return err;
            if(c->map[c->slots-1].role==SLOT_DATA){
                if(n->raw_length>STATE_TOTAL-data_bytes)return TX_BUDGET;
                data_bytes+=n->raw_length;
            }
        }
        c->first=0;
    }
    while(cursor<document->nodes->len&&tag(g_ptr_array_index(document->nodes,cursor),"#text"))cursor++;
    if(cursor!=document->nodes->len||!c->assets||!c->layers)return TX_FORMAT;
    for(unsigned i=0;i<document->nodes->len;i++){
        Node *n=g_ptr_array_index(document->nodes,i);
        if((n->text&&!mixed_light(n->parent))||!n->parent||tag(n,"script")||tag(n,"meta"))continue;
        c->nodes++;
    }
    return c->nodes&&c->nodes<=TX_NODES&&c->known+2*c->assets<=TX_PROGRAM?TX_OK:TX_BUDGET;
}
static unsigned preflight(const Record *doc){
    g_autofree char *csp=g_strjoinv(", ",(char **)doc->fields);
    document=parse_mode(doc->url,doc->body,doc->size,FALSE,csp,FALSE,NULL,NULL);
    Markup raw={0};
    unsigned result=TX_FORMAT;
    if(document&&mark_parse(doc->body,doc->size,&raw)&&validate_markup(&raw,doc->body,doc->size))
        result=inspect_map(doc,&raw);
    markup_free(&raw);return result;
}
