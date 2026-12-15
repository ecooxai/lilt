/* Bounded, inherited source lists. Policy may remove an existing permission
 * but never grants an origin, media device, filesystem or script capability.
 * Unsupported source patterns cannot match. This is not a full CSP engine. */
#include "lilt.h"
#include <string.h>

#define POLICY_LIMIT LILT_MAX_CSP_BYTES
#define POLICY_LAYERS LILT_MAX_CSP_FIELDS
#define POLICY_TOKENS 256

typedef struct {
    gboolean present, self, http, https, blob, unsafe_inline, hashes, hash_attrs;
    GPtrArray *origins,*secrets;
} Sources;

typedef struct {
    Sources rule[CSP_COUNT];
} Layer;
struct DocPolicy {
    guint count,bytes,tokens;
    gboolean closed;
    Layer *layers[POLICY_LAYERS];
};
void policy_clear(Document *d){
    DocPolicy *p=d->policy;
    if(!p)return;
    for(guint i=0;i<p->count;i++){
        Layer *layer=p->layers[i];
        for(int j=0;j<CSP_COUNT;j++){
            g_clear_pointer(&layer->rule[j].origins,g_ptr_array_unref);
            g_clear_pointer(&layer->rule[j].secrets,g_ptr_array_unref);
        }
        g_free(layer);
    }
    g_clear_pointer(&d->policy,g_free);
}

static void item(GPtrArray **a,const char *s){
    if(!*a)*a=g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(*a,g_strdup(s));
}
static gboolean contains(const GPtrArray *a,const char *s){
    if(a&&s)for(guint i=0;i<a->len;i++)
        if(!strcmp(s,g_ptr_array_index(a,i)))return TRUE;
    return FALSE;
}
static const char *const directives[CSP_COUNT]={
    "default-src","img-src","media-src","connect-src","style-src",
    "style-src-elem","style-src-attr","script-src","script-src-elem","base-uri","form-action"
};
static const char *const signatures[]={"nonce-","sha256-","sha384-","sha512-"};
static gboolean exact_source(const char *s){
    if(!s||!*s)return FALSE;
    while(g_ascii_isalnum(*s)||(*s&&strchr("-+/_",*s)))s++;
    if(*s=='=')s++;
    if(*s=='=')s++;
    return !*s;
}
static void ingest(Sources *list,char *word){
    if(!g_ascii_strcasecmp(word,"'self'"))list->self=TRUE;
    else if(!g_ascii_strcasecmp(word,"'unsafe-inline'"))list->unsafe_inline=TRUE;
    else if(!g_ascii_strcasecmp(word,"'unsafe-hashes'"))list->hash_attrs=TRUE;
    else if(!strcmp(word,"*"))list->http=list->https=TRUE;
    else if(!g_ascii_strcasecmp(word,"http:"))list->http=list->https=TRUE;
    else if(!g_ascii_strcasecmp(word,"https:"))list->https=TRUE;
    else if(!g_ascii_strcasecmp(word,"blob:"))list->blob=TRUE;
    else if(*word=='\''&&strlen(word)>2&&word[strlen(word)-1]=='\''){
        word[strlen(word)-1]=0;
        ++word;
        for(guint i=0;i<G_N_ELEMENTS(signatures);i++){
            size_t n=strlen(signatures[i]);
            if(g_ascii_strncasecmp(word,signatures[i],n))continue;
            if(!exact_source(word+n))return;
            /* A nonce or hash makes unsafe-inline ineffective. */
            list->hashes=TRUE;
            memcpy(word,signatures[i],n);
            item(&list->secrets,word);
            return;
        }
    }else{
        const char *host=strstr(word,"://");
        if(!host)return;
        const char *tail=host+3+strcspn(host+3,"/?#");
        char tuple[320];
        if((!*tail||!strcmp(tail,"/"))&&origin_authority(word,tuple,sizeof tuple))
            item(&list->origins,tuple);
    }
}
void policy_add(Document *d,const char *raw){
    if(!raw||!*raw)return;
    if(!d->policy)d->policy=g_new0(DocPolicy,1);
    DocPolicy *p=d->policy;
    if(p->closed)return;
    gsize len=strlen(raw);
    if(len>POLICY_LIMIT-p->bytes){p->closed=TRUE;return;}
    p->bytes+=len;
    g_auto(GStrv) combined=g_strsplit(raw,",",POLICY_LAYERS+1);
    for(int i=0;combined[i];i++){
        if(!*g_strstrip(combined[i]))continue;
        if(p->count==POLICY_LAYERS){p->closed=TRUE;return;}
        Layer *l=p->layers[p->count++]=g_new0(Layer,1);
        g_auto(GStrv) lines=g_strsplit(combined[i],";",-1);
        for(int j=0;lines[j];j++){
            char *line=g_strstrip(lines[j]);
            if(!*line)continue;
            g_auto(GStrv) words=g_strsplit_set(line," \t\f\r\n",-1);
            int k=0;
            for(;k<CSP_COUNT;k++)if(!g_ascii_strcasecmp(words[0],directives[k]))break;
            if(k==CSP_COUNT||l->rule[k].present)continue;
            Sources *list=&l->rule[k];list->present=TRUE;
            for(int m=1;words[m];m++){
                if(!*words[m])continue;
                if(++p->tokens>POLICY_TOKENS){p->closed=TRUE;return;}
                ingest(list,words[m]);
            }
        }
    }
}
static const Sources *active(const Layer *l,PolicyKind kind){
    if(!l->rule[kind].present){
        if(kind==CSP_STYLE_ELEM||kind==CSP_STYLE_ATTR)kind=CSP_STYLE;
        if(kind==CSP_SCRIPT_ELEM)kind=CSP_SCRIPT;
        if(!l->rule[kind].present&&kind!=CSP_BASE&&kind!=CSP_FORM)kind=CSP_DEFAULT;
    }
    return l->rule[kind].present?&l->rule[kind]:NULL;
}
gboolean policy_url(const Document *d,PolicyKind kind,const char *url){
    const DocPolicy *p=d->policy;
    if(!url||!*url)return FALSE;
    if(!p)return TRUE;
    if(p->closed)return FALSE;
    char tuple[320]={0};
    gboolean blob=!g_ascii_strncasecmp(url,"blob:",5);
    gboolean web=!blob&&origin_authority(url,tuple,sizeof tuple);
    for(guint i=0;i<p->count;i++){
        const Sources *list=active(p->layers[i],kind);
        if(!list)continue;
        if(blob&&list->blob)continue;
        if(web&&((list->self&&!strcmp(tuple,d->origin.tuple))||
            (list->http&&g_str_has_prefix(tuple,"http://"))||
            (list->https&&g_str_has_prefix(tuple,"https://"))||
            contains(list->origins,tuple)))continue;
        return FALSE;
    }
    return TRUE;
}
static char *digest_source(guint algorithm,const char *text){
    static const GChecksumType algorithms[]={G_CHECKSUM_SHA256,G_CHECKSUM_SHA384,G_CHECKSUM_SHA512};
    g_autoptr(GChecksum) sum=g_checksum_new(algorithms[algorithm]);
    guint8 hash[64];gsize size=sizeof hash;
    g_checksum_update(sum,(const guchar *)text,-1);
    g_checksum_get_digest(sum,hash,&size);
    g_autofree char *encoded=g_base64_encode(hash,size);
    return g_strconcat(signatures[algorithm+1],encoded,NULL);
}
gboolean policy_inline(const Document *d,PolicyKind kind,const Node *n,const char *text){
    const DocPolicy *p=d->policy;
    if(!p)return TRUE;
    if(p->closed||!text)return FALSE;
    const char *nonce=kind==CSP_STYLE_ATTR?NULL:attr(n,"nonce");
    g_autofree char *candidate=nonce&&*nonce&&strlen(nonce)<1024?g_strconcat("nonce-",nonce,NULL):NULL;
    g_auto(GStrv) hashes=NULL;
    for(guint i=0;i<p->count;i++){
        const Sources *list=active(p->layers[i],kind);
        if(!list||(list->unsafe_inline&&!list->hashes)||contains(list->secrets,candidate))continue;
        if(!list->hashes||(kind==CSP_STYLE_ATTR&&!list->hash_attrs))return FALSE;
        if(!hashes){
            hashes=g_new0(char *,4);
            for(guint j=0;j<3;j++)hashes[j]=digest_source(j,text);
        }
        if(!contains(list->secrets,hashes[0])&&!contains(list->secrets,hashes[1])&&
           !contains(list->secrets,hashes[2]))return FALSE;
    }
    return TRUE;
}
