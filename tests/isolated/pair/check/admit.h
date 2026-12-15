#ifndef LILT_PAIR_ADMISSION
#error For the disconnected comparison only
#endif
/* Strict bounded wire snapshots authored for this lab, not a replacement
 * HTTP parser. Authority, policy and content are checked before the two
 * arms can be prepared. No recovery, rewriting or synthetic declarations. */
#include "admit_policy.h"
#include "tests/isolated/static.h"
unsigned stop_stage=STOP_PACKET;
typedef struct {
    const char *html;
    size_t size;
    char *policy;
    char *meta;
} Envelope;
typedef struct {
    Node *node;
    guint index,offset,length,phase,external;
    char url[512];
} Slot;
static Slot map_slots[MAX_SLOTS];

static int field_snapshot(const char *raw,int html,size_t bytes,char **policy,const char **mime){
    if(!raw||!bytes||strlen(raw)>4096||!g_str_has_suffix(raw,"\r\n\r\n"))return 0;
    g_auto(GStrv) lines=g_strsplit(raw,"\r\n",12);
    unsigned has_type=0,has_length=0,layers=0;
    char size[24];g_snprintf(size,sizeof size,"%zu",bytes);
    for(unsigned i=0;lines[i];i++){
        char *s=lines[i];
        if(!*s){
            if(!lines[i+1]||lines[i+1][0]||lines[i+2])return 0;
            return has_type==1&&has_length==1&&(!html||layers==2);
        }
        for(char *z=s;*z;z++)if(*z<' '||*z>'~')return 0;
        char *v=strstr(s,": ");
        if(!v||v==s||!v[2])return 0;
        *v=0;v+=2;
        if(!g_ascii_strcasecmp(s,"Content-Type")){
            if(has_type++)return 0;
            char *param=strchr(v,';');
            if(param){
                if(g_ascii_strcasecmp(param,"; charset=UTF-8"))return 0;
                *param=0;
            }
            if(html){
                if(g_ascii_strcasecmp(v,"text/html")||!param)return 0;
            }else{
                if(!classic_mime(v))return 0;
                *mime=!g_ascii_strcasecmp(v,"text/javascript")?"text/javascript":"application/javascript";
            }
        }else if(!g_ascii_strcasecmp(s,"Content-Length")){
            if(has_length++||strcmp(v,size))return 0;
        }else if(html&&!g_ascii_strcasecmp(s,"Content-Security-Policy")){
            if(++layers>2||strchr(v,','))return 0;
            char *merged=*policy?g_strconcat(*policy,",",v,NULL):g_strdup(v);
            g_free(*policy);*policy=merged;
        }else return 0;
    }
    return 0;
}
/* Separate from entry_policy() and external_policy(). Intersect every
 * list, including the earlier meta. A host expression can authorize an
 * external script only without strict-dynamic. Never authorizes inline.
 * The narrow fixture grammar rejects directives it does not understand. */
static int layers_allow(const char *policies,const char *nonce,int ext){
    if(!*nonce||strlen(nonce)>128)return 0;
    g_autofree char *term=g_strdup_printf("'nonce-%s'",nonce);
    if(!classic_digest(term))return 0;
    g_auto(GStrv) groups=g_strsplit(policies,",",4);
    for(unsigned i=0;groups[i];i++){
        if(i>=3||!*groups[i])return 0;
        int script=-1,fallback=-1;
        unsigned seen=0;
        g_auto(GStrv) rules=g_strsplit(groups[i],";",10);
        for(unsigned j=0;rules[j];j++){
            char *text=g_strstrip(rules[j]);
            if(!*text)return 0;
            g_auto(GStrv) words=g_strsplit(text," ",16);
            unsigned bit=!strcmp(words[0],"script-src")?1:!strcmp(words[0],"default-src")?2:
                !strcmp(words[0],"object-src")?4:!strcmp(words[0],"connect-src")?8:
                !strcmp(words[0],"base-uri")?16:0;
            if(!bit||(seen&bit)||!words[1])return 0;
            seen|=bit;
            if(bit>2){if(strcmp(words[1],"'none'")||words[2])return 0;continue;}
            unsigned match=0,any=0,self=0,strict=0,literal=0;
            for(unsigned k=1;words[k];k++){
                const char *token=words[k];
                if(!strcmp(token,"'none'")){if(k!=1||words[k+1])return 0;}
                else if(!strcmp(token,"'self'"))self++;
                else if(!strcmp(token,"'strict-dynamic'"))strict++;
                else if(!strcmp(token,"'unsafe-inline'"))literal++;
                else if(g_str_has_prefix(token,"'nonce-")&&classic_digest(token)){
                    any++;match+=!strcmp(token,term);
                }else return 0;
            }
            if(self>1||strict>1||literal>1||match>1||(strict&&!any))return 0;
            int allowed=match||(!strict&&(ext?self:(literal&&!any)));
            if(bit==1)script=allowed;else fallback=allowed;
        }
        if((script<0?fallback:script)!=1)return 0;
    }
    return 1;
}
static int narrow_path(const char *src,char url[512]){
    const char *p=g_str_has_prefix(src,REMOTE)?src+strlen(REMOTE):src;
    if(*p!='/'||p[1]=='/'||strlen(p)>420)return 0;
    g_auto(GStrv) segments=g_strsplit(p+1,"/",-1);
    if(!segments[0])return 0;
    for(unsigned i=0;segments[i];i++){
        const char *part=segments[i];
        if(!*part||!strcmp(part,".")||!strcmp(part,".."))return 0;
        for(;*part;part++)if(!g_ascii_isalnum(*part)&&!strchr("-_=.+~",*part))return 0;
    }
    g_autofree char *absolute=resolve_url(doc->base,src);
    int n=g_snprintf(url,512,"%s%s",REMOTE,p);
    return n>0&&n<512&&absolute&&!strcmp(absolute,url)&&origin_allows(&doc->origin,url);
}
/* Independent raw tag pass. Match the whole authored sequence against
 * parser nodes, including otherwise non-executable state and the grantless
 * slot. Truncated strings, duplicate names, handlers and unmodeled forms
 * are an admission failure rather than an alternate parsing path. */
static int match_tag(const Envelope *e,Slot *s,size_t *cursor){
    static const char *const legal[]={"id","type","nonce","src","integrity","crossorigin",
        "async","defer","nomodule"};
    const char *start=e->html+*cursor;
    if(!g_str_has_prefix(start,"<script "))return 0;
    unsigned attrs=0;
    const char *p=start+7;
    while(*p==' '){
        p++;
        const char *name=p;
        while(g_ascii_isalpha(*p))p++;
        if(p==name||p-name>24)return 0;
        unsigned i=0;
        while(i<G_N_ELEMENTS(legal)&&(strlen(legal[i])!=(size_t)(p-name)||
            memcmp(legal[i],name,p-name)))i++;
        if(i==G_N_ELEMENTS(legal)||(attrs&(1u<<i))||!field_has(s->node,legal[i]))return 0;
        attrs|=1u<<i;
        if(i>=6){if(*p=='=')return 0;continue;}
        if(*p!='='||p[1]!='"')return 0;
        p+=2;
        const char *value=p;
        while(*p&&*p!='"'){
            if(*p<' '||*p>'~'||strchr("<>&",*p))return 0;
            p++;
        }
        if(*p!='"'||p-value>512)return 0;
        const char *parsed=attr(s->node,legal[i]);
        if(strlen(parsed)!=(size_t)(p-value)||memcmp(parsed,value,p-value))return 0;
        p++;
    }
    if(*p!='>'||p-start>1024||!(attrs&1))return 0;
    p++;
    const char *stop=strstr(p,"</script>");
    if(!stop||stop-p>4096)return 0;
    s->offset=(guint)(p-e->html);s->length=(guint)(stop-p);
    *cursor=(size_t)(stop-e->html)+9;
    return *cursor<=e->size&&s->offset==s->node->raw_offset&&s->length==s->node->raw_length;
}
static int eligible(Envelope *e,unsigned count,unsigned target){
    stop_stage=STOP_MARKUP;
    if(!doc||doc->policy_incomplete||doc->truncated||doc->nodes->len>256||!doc->body||
       !doc->origin.document_id||!origin_allows(&doc->origin,ADDRESS)||
       strcmp(doc->base,ADDRESS)||strcmp(doc->title,"initial"))return 0;
    unsigned scripts=0;
    for(guint j=0;j<doc->nodes->len;j++){
        Node *n=g_ptr_array_index(doc->nodes,j);
        if(tag(n,"base")||tag(n,"template")||template_content(n))return 0;
        if(tag(n,"meta")){
            if(scripts||e->meta||strcmp(attr(n,"http-equiv"),"Content-Security-Policy"))return 0;
            e->meta=(char *)attr(n,"content");
            if(!*e->meta||strpbrk(e->meta,"<>\"&,"))return 0;
        }
        if(tag(n,"script")){
            if(scripts>=count||n->script||n->script_url||!n->parent||n->parent->parent!=doc->body||
               !tag(n->parent,"div")||strcmp(attr(n->parent,"id"),"tray"))return 0;
            map_slots[scripts++]=(Slot){.node=n,.index=j+1};
        }
    }
    if(!e->meta||scripts!=count||!doc->policy)return 0;
    stop_stage=STOP_SPAN;
    g_autofree char *prefix=g_strdup_printf("<!doctype html><html><head><title>initial</title>"
        "<meta http-equiv=\"Content-Security-Policy\" content=\"%s\">"
        "</head><body><div id=\"tray\">",e->meta);
    if(!g_str_has_prefix(e->html,prefix))return 0;
    size_t cursor=strlen(prefix);
    for(unsigned i=0;i<count;i++){
        Slot *s=map_slots+i;Node *n=s->node;
        char id[16];g_snprintf(id,sizeof id,"s%u",i+1);
        if(!match_tag(e,s,&cursor)||strcmp(attr(n,"id"),id))return 0;
        s->external=field_has(n,"src");
        if(s->external&&s->length)return 0;
        s->phase=state_type(attr(n,"type"))?STATE_DATA:field_has(n,"async")?ASYNC:
            field_has(n,"defer")?POST_PARSE:EARLY;
        phases[i]=s->phase;
    }
    if(strcmp(e->html+cursor,"</div></body></html>"))return 0;
    stop_stage=STOP_POLICY;
    if(!entry_policy(e->policy,NULL)||!classic_policy(e->meta))return 0;
    unsigned omissions=0,candidates=0,approved=0;
    for(unsigned i=0;i<count;i++){
        Slot *s=map_slots+i;Node *n=s->node;
        stop_stage=STOP_ROLE;
        if(field_has(n,"nomodule")||(field_has(n,"defer")&&field_has(n,"async"))||
           (field_has(n,"crossorigin")&&strcmp(attr(n,"crossorigin"),"anonymous")))return 0;
        if(s->phase==STATE_DATA){
            if(s->external||!s->length||field_has(n,"nonce")||field_has(n,"integrity")||
                field_has(n,"defer")||field_has(n,"async"))return 0;
            continue;
        }
        if(*attr(n,"type")&&!classic_mime(attr(n,"type")))return 0;
        if(s->external){
            if(!narrow_path(attr(n,"src"),s->url))return 0;
        }else if(!s->length||s->phase!=EARLY||field_has(n,"integrity")||field_has(n,"crossorigin"))return 0;
        const char *nonce=attr(n,"nonce");
        stop_stage=STOP_POLICY;
        if(!entry_policy(e->policy,nonce)||!layers_allow(e->policy,nonce,s->external)||
            !layers_allow(e->meta,nonce,s->external))return 0;
        if(!s->external)continue;
        if(!external_policy(e->policy,nonce,doc->origin.tuple)||
           !external_policy(e->meta,nonce,doc->origin.tuple))return 0;
        stop_stage=STOP_NOMINATION;
        for(unsigned k=0;k<i;k++)if(map_slots[k].external&&!strcmp(s->url,map_slots[k].url))return 0;
        unsigned why=0;
        g_autofree char *ordinary=entry_source(doc,n,e->policy,&why);
        /* This calls the original unchanged discovery rule. The independent
         * path, span, role and CSP checks above are not inferred from why. */
        if(!ordinary){
            if(why!=OMIT_EXT||g_str_has_suffix(s->url,".js")||i+1!=target)return 0;
            omissions++;
        }else{
            if(why||strcmp(ordinary,s->url)||i+1==target)return 0;
            approved++;
        }
        candidates++;
    }
    stop_stage=STOP_NOMINATION;
    return omissions==1&&approved>=1&&approved<=6&&approved+1==candidates;
}

static int response_record(Reader *c,const Envelope *e,GChecksum *common,unsigned i,int grantless){
    Slot *s=map_slots+i;Node *n=s->node;
    uint32_t words[6],blank[]={i+1,s->phase,0,0,0,0};
    const unsigned char *at=c->p;
    stop_stage=STOP_MAP;
    if(!numbers(c,words,6)||words[0]!=i+1||words[1]!=s->phase)return 0;
    if(!s->external||grantless){
        if(memcmp(blank,words,sizeof blank))return 0;
        if(!s->external){
            stop_stage=STOP_POLICY;
            g_autofree char *text=g_strndup(e->html+s->offset,s->length);
            if(s->phase!=STATE_DATA&&!policy_inline(doc,CSP_SCRIPT_ELEM,n,text))return 0;
            n->script=g_steal_pointer(&text);
        }
    }else{
        if(words[2]!=200)return 0;
        g_autofree char *url=text_piece(c,words[3],511);
        if(!url||strcmp(url,s->url))return 0;
        stop_stage=STOP_HEADER;
        g_autofree char *raw=text_piece(c,words[4],1024);
        const char *mime=NULL;
        if(!field_snapshot(raw,0,words[5],NULL,&mime))return 0;
        stop_stage=STOP_CONTENT;
        g_autofree char *body=text_piece(c,words[5],4096);
        if(!body)return 0;
        g_autoptr(GBytes) bytes=g_bytes_new_static(body,words[5]);
        Response r={.status=200,.url=url,.mime=(char *)mime,.body=bytes};
        if(!classic_source(doc,n,&r,4097))return 0;
    }
    if(i+1==ready.candidate)g_checksum_update(common,(const unsigned char *)blank,sizeof blank);
    else g_checksum_update(common,at,c->p-at);
    return 1;
}

static int mapped(unsigned i,const ProgramInfo *p,int withheld){
    const Slot *s=map_slots+i;
    if(i==0&&s->phase!=EARLY)return 0;
    if(p->order!=s->index||strcmp(p->id,attr(s->node,"id"))||
       strcmp(p->source,attr(s->node,"src"))||strcmp(p->integrity,attr(s->node,"integrity"))||
       strcmp(p->type,attr(s->node,"type"))||strcmp(p->url,withheld?"":s->url))return 0;
    return !withheld||(s->external&&!s->node->script&&!s->node->script_url);
}
int pair_plan(const Grant *g,const unsigned char *packet,Prepared *out){
    (void)inline_source;(void)classic_document;
    if(doc||input)return 0;
    Reader c={packet,g->bytes};
    uint32_t words[8];
    if(!numbers(&c,words,8)||words[0]!=CASE||words[1]!=g->role||
        words[2]!=g->example||words[7])return 0;
    unsigned count=words[3],target=words[4];
    if(count<4||count>MAX_SLOTS||target<=1||target>=count)return 0;
    stop_stage=STOP_DOCUMENT;
    g_autofree char *raw=text_piece(&c,words[5],4096);
    g_autofree char *html=text_piece(&c,words[6],8192);
    g_autofree char *policy=NULL;
    if(!html||!field_snapshot(raw,1,words[6],&policy,NULL))return 0;
    doc=parse_mode(ADDRESS,html,words[6],FALSE,policy,FALSE,NULL,NULL);
    Envelope e={.html=html,.size=words[6],.policy=policy};
    if(!eligible(&e,count,target))return 0;
    /* No script response bytes consumed before complete nomination. */
    g_autoptr(GChecksum) common=g_checksum_new(G_CHECKSUM_SHA256);
    if(!common)return 0;
    g_checksum_update(common,packet+8,c.p-(packet+8));
    ready.candidate=target;
    for(unsigned i=0;i<count;i++)
        if(!response_record(&c,&e,common,i,g->role==1&&i+1==target))return 0;
    stop_stage=STOP_MAP;
    if(c.size)return 0;
    doc->viewport_w=800;doc->viewport_h=600;
    stop_stage=STOP_PROJECTION;
    return stage_page(g,out,count,target,common);
}
