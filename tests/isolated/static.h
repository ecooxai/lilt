#ifndef LILT_ENTRY_STATIC_H
#define LILT_ENTRY_STATIC_H
/* The test broker only considers a simple subset of same-origin HTTPS
 * classic script paths, never an import, query or fragment or navigation.
 * Both discovery and execution use the original immutable document policy. */
#include "path.h"
static int source_host(const char *term,const char *tuple){
    if(!g_str_has_prefix(tuple,"https://"))return 0;
    if(!g_ascii_strcasecmp(term,"'self'")||!g_ascii_strcasecmp(term,"https:")||
       !strcmp(term,"*")||!g_ascii_strcasecmp(term,tuple))return 1;
    const char *host=tuple+8;
    if(!g_ascii_strncasecmp(term,"https://",8))term+=8;
    if(!g_ascii_strcasecmp(term,host))return 1;
    /* A wildcard must match one or more complete host labels, never
     * the suffix itself. Custom ports and paths stay unsupported. */
    if(strncmp(term,"*.",2)||!term[2]||strpbrk(term,"/:?#"))return 0;
    gsize n=strlen(host),suffix=strlen(term+1);
    return n>suffix&&!g_ascii_strcasecmp(host+n-suffix,term+1);
}
static int external_layer(char **words,const char *nonce,const char *tuple){
    int match=0,strict=0,host=0;
    for(unsigned j=1;words[j];j++){
        const char *w=words[j];
        if(!*w)continue;
        if(!g_ascii_strcasecmp(w,"'strict-dynamic'"))strict=1;
        if(!strcmp(w,nonce)&&classic_digest(w))match=1;
        if(source_host(w,tuple))host=1;
    }
    /* Site expressions cannot authorize a parser-inserted script in a
     * strict-dynamic policy. Exact nonces are checked independently. */
    return match||(!strict&&host);
}
static int external_policy(const char *header,const char *nonce,const char *tuple){
    if(!header||!nonce||!*nonce||strlen(nonce)>=1024)return 0;
    g_autofree char *token=g_strdup_printf("'nonce-%s'",nonce);
    if(!classic_digest(token))return 0;
    g_auto(GStrv) layers=g_strsplit(header,",",17);
    for(unsigned i=0;layers[i];i++){
        if(i==16)return 0;
        int script=-1,fallback=-1;
        g_auto(GStrv) dirs=g_strsplit(layers[i],";",-1);
        for(unsigned j=0;dirs[j];j++){
            char *line=g_strstrip(dirs[j]);if(!*line)continue;
            g_auto(GStrv) w=g_strsplit_set(line," \t\r\n\f",-1);
            if(!g_ascii_strcasecmp(w[0],"sandbox")||!g_ascii_strcasecmp(w[0],"script-src-elem")||
               !g_ascii_strcasecmp(w[0],"require-sri-for"))return 0;
            int *slot=!g_ascii_strcasecmp(w[0],"script-src")?&script:
                (!g_ascii_strcasecmp(w[0],"default-src")?&fallback:NULL);
            if(!slot)continue;
            if(*slot!=-1)return 0;
            *slot=external_layer(w,token,tuple);
        }
        if((script!=-1?script:fallback)==0)return 0;
    }
    return 1;
}
enum { OMIT_METADATA=1, OMIT_NONCE, OMIT_CREDENTIAL, OMIT_LAYER, OMIT_META,
       OMIT_EXTERNAL, OMIT_QUERY, OMIT_FRAGMENT, OMIT_PATH, OMIT_BASE, OMIT_NOMODULE, OMIT_TYPE,
       OMIT_EXT, OMIT_LENGTH, OMIT_SEGMENT, OMIT_CHAR };
static char *entry_source(Document *d,const Node *n,const char *policy,unsigned *reason){
    const char *src=attr(n,"src"),*nonce=attr(n,"nonce"),*cors=attr(n,"crossorigin");
    *reason=OMIT_METADATA;
    if(!n->raw_offset)return NULL;
    *reason=OMIT_NONCE;
    if(!entry_policy(policy,nonce))return NULL;
    *reason=OMIT_CREDENTIAL;
    if(*cors&&g_ascii_strcasecmp(cors,"anonymous"))return NULL;
    *reason=OMIT_LAYER;
    if(!external_policy(policy,nonce,d->origin.tuple))return NULL;
    *reason=OMIT_META;
    for(guint k=0;k<d->nodes->len;k++){
        const Node *m=g_ptr_array_index(d->nodes,k);
        if(template_content(m)||!tag(m,"meta"))continue;
        if(!g_ascii_strcasecmp(attr(m,"http-equiv"),"content-security-policy")&&
           !external_policy(attr(m,"content"),nonce,d->origin.tuple))return NULL;
    }
    const char *path=src;
    if(g_str_has_prefix(src,d->origin.tuple))path+=strlen(d->origin.tuple);
    *reason=OMIT_EXTERNAL;
    if(*path!='/'||path[1]=='/')return NULL;
    *reason=OMIT_QUERY;
    if(strchr(path,'?'))return NULL;
    *reason=OMIT_FRAGMENT;
    if(strchr(path,'#'))return NULL;
    *reason=OMIT_EXT;
    if(!g_str_has_suffix(path,".js"))return NULL;
    *reason=OMIT_LENGTH;
    if(strlen(path)>420)return NULL;
    *reason=OMIT_SEGMENT;
    if(strstr(path,"//")||strstr(path,"/../")||strstr(path,"/./"))return NULL;
    *reason=OMIT_CHAR;
    if(!static_path(path))return NULL;
    *reason=OMIT_BASE;
    g_autofree char *expected=g_strconcat(d->origin.tuple,path,NULL);
    char *url=resolve_url(d->base,src);
    if(!url||strcmp(url,expected)||!origin_allows(&d->origin,url)){g_free(url);return NULL;}
    *reason=0;
    return url;
}
#endif
