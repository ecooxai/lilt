#ifndef LILT_CLASSIC_POLICY_H
#define LILT_CLASSIC_POLICY_H
/* Conservative subset for the two-origin fixture runner only. Omitted or
 * unsupported policies DO NOT authorize script loading. Not a general CSP
 * implementation. This code is not linked into the public GUI or CLI. */
#include "lilt.h"
#include "controls.h"
#include <string.h>

/* Only the test-only, two-origin loader can use this. Authorization of
 * an individual inline body is still enforced by the document policy. */
static gboolean classic_digest(const char *value){
    static const char *const prefixes[]={"'nonce-","'sha256-","'sha384-","'sha512-"};
    for(guint i=0;i<G_N_ELEMENTS(prefixes);i++){
        const char *p=value+MIN(strlen(value),strlen(prefixes[i]));
        if(g_ascii_strncasecmp(value,prefixes[i],strlen(prefixes[i])))continue;
        if(!g_ascii_isalnum(*p)&&!(*p&&strchr("-+/_",*p)))return FALSE;
        while(g_ascii_isalnum(*p)||(*p&&strchr("-+/_",*p)))p++;
        if(*p=='=')p++;
        if(*p=='=')p++;
        return *p=='\''&&!p[1];
    }
    return FALSE;
}
static gboolean classic_policy(const char *header){
    if(!header||!*header||strchr(header,','))return FALSE;
    int choice[3]={0};gboolean valid=TRUE;
    gchar **directives=g_strsplit(header,";",32);
    for(guint i=0;valid&&directives[i];i++){
        char *line=g_strstrip(directives[i]);if(!*line)continue;
        char **parts=g_strsplit_set(line," \t\r\n\f",-1);
        char *name=parts[0],*token=NULL;int at=-1;
        if(!g_ascii_strcasecmp(name,"default-src"))at=0;
        else if(!g_ascii_strcasecmp(name,"script-src"))at=1;
        else if(!g_ascii_strcasecmp(name,"script-src-elem"))at=2;
        else if(g_ascii_strcasecmp(name,"base-uri")&&g_ascii_strcasecmp(name,"object-src")&&
                g_ascii_strcasecmp(name,"connect-src")&&g_ascii_strcasecmp(name,"media-src")&&
                g_ascii_strcasecmp(name,"img-src")&&g_ascii_strcasecmp(name,"style-src"))valid=FALSE;
        int protected=0;
        for(int j=1;parts[j];j++)if(*parts[j]){
            if(at>0&&classic_digest(parts[j])){protected++;continue;}
            if(token)valid=FALSE;
            token=parts[j];
        }
        int mode=!token?0:!g_ascii_strcasecmp(token,"'none'")?-1:!g_ascii_strcasecmp(token,"'self'")?1:0;
        /* A single canonical connect-src tuple may narrow fetch to an
         * independently authorized test peer; it never grants script access. */
        if(!mode&&token&&!g_ascii_strcasecmp(name,"connect-src")){
            char tuple[320];
            if(origin_authority(token,tuple,sizeof tuple)&&!strcmp(token,tuple))mode=2;
        }
        if(!mode&&token&&!g_ascii_strcasecmp(name,"media-src")&&!g_ascii_strcasecmp(token,"blob:"))mode=3;
        if(!mode&&token&&!g_ascii_strcasecmp(name,"style-src")&&!g_ascii_strcasecmp(token,"'unsafe-inline'"))mode=3;
        if(protected){
            if(token&&mode!=1)valid=FALSE;
            if(!token)mode=1;
        }
        if(!mode)valid=FALSE;
        if(at>=0){if(choice[at])valid=FALSE;choice[at]=mode;}
        g_strfreev(parts);
    }
    g_strfreev(directives);
    for(int i=2;i>=0;i--)if(choice[i])return valid&&choice[i]==1;
    return FALSE;
}
static gboolean integrity_matches(const char *metadata,GBytes *bytes){
    /* SRI: prefer the strongest supplied algorithm; do not accept unparsed
     * extensions or malformed metadata as permission to execute. */
    if(!metadata||!*metadata||strlen(metadata)>1024)return FALSE;
    gboolean ok=TRUE,match=FALSE;int strongest=0;
    char **tokens=g_strsplit_set(metadata," \t\r\n\f",-1);
    for(int i=0;ok&&tokens[i];i++){
        const char *token=tokens[i];if(!*token)continue;
        GChecksumType alg;
        if(g_str_has_prefix(token,"sha256-"))alg=G_CHECKSUM_SHA256;
        else if(g_str_has_prefix(token,"sha384-"))alg=G_CHECKSUM_SHA384;
        else if(g_str_has_prefix(token,"sha512-"))alg=G_CHECKSUM_SHA512;
        else {ok=FALSE;break;}
        gsize expected=(gsize)g_checksum_type_get_length(alg);
        if(expected>64||!expected){ok=FALSE;break;}
        if((int)expected<strongest)continue;
        if((int)expected>strongest){strongest=(int)expected;match=FALSE;}
        gsize n=0,size=0;
        const guchar *value=g_bytes_get_data(bytes,&size);
        guint8 *digest=g_base64_decode(token+7,&n);
        if(!digest||n!=expected){g_free(digest);ok=FALSE;break;}
        char *canonical=g_base64_encode(digest,n);
        ok=!strcmp(canonical,token+7);g_free(canonical);
        guint8 buffer[64];gsize room=sizeof buffer;
        GChecksum *sum=g_checksum_new(alg);
        g_checksum_update(sum,value,(gssize)size);g_checksum_get_digest(sum,buffer,&room);
        g_checksum_free(sum);
        if(room==n&&!memcmp(buffer,digest,n))match=TRUE;
        g_free(digest);
    }
    g_strfreev(tokens);return ok&&match;
}
static gboolean classic_mime(const char *type){
    return type&&(!g_ascii_strcasecmp(type,"text/javascript")||!g_ascii_strcasecmp(type,"application/javascript"));
}
static gboolean classic_document(const Document *d,const Response *r){
    if(!d||d->truncated||d->policy_incomplete||!r||r->status!=200||
       !d->origin.document_id||!origin_allows(&d->origin,r->url)||
       !classic_policy(r->csp)||g_strcmp0(d->base,d->url)||g_ascii_strcasecmp(r->mime,"text/html"))return FALSE;
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(template_content(n))continue;
        if(tag(n,"base"))return FALSE;
        if(tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"content-security-policy")&&
           !classic_policy(attr(n,"content")))return FALSE;
    }
    return TRUE;
}
static char *inline_source(const Document *d,const Response *r,const Node *n,gsize remaining){
    if(!n->raw_length||n->raw_length>=remaining||!n->raw_offset||
       field_has(n,"src")||field_has(n,"integrity")||d->truncated||d->policy_incomplete||
       g_ascii_strcasecmp(r->mime,"text/html"))return NULL;
    gsize size=0;
    const char *body=g_bytes_get_data(r->body,&size);
    if(n->raw_offset>size||n->raw_length>size-n->raw_offset)return NULL;
    char *text=g_strndup(body+n->raw_offset,n->raw_length);
    if(policy_inline(d,CSP_SCRIPT_ELEM,n,text))return text;
    g_free(text);return NULL;
}
static gboolean classic_source(const Document *d,Node *n,Response *r,gsize remaining){
    if(!r||r->status!=200||!classic_mime(r->mime)||!origin_allows(&d->origin,r->url))return FALSE;
    gsize length;const char *source=g_bytes_get_data(r->body,&length);
    if(!length||length>=remaining||!g_utf8_validate(source,(gssize)length,NULL))return FALSE;
    if(field_has(n,"integrity")&&!integrity_matches(attr(n,"integrity"),r->body))return FALSE;
    n->script=g_strndup(source,length);n->script_url=g_strdup(r->url);return TRUE;
}
#endif
