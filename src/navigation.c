/* Declarative refresh and user-initiated URL-bar search. Refresh follows
 * the HTML parsing algorithm, restricted here to same-origin HTTP(S).
 * https://html.spec.whatwg.org/multipage/semantics.html#attr-meta-http-equiv-refresh
 */
#include "lilt.h"
#include "controls.h"
#include <string.h>
static const char *skip_space(const char *p){while(g_ascii_isspace(*p))p++;return p;}
static char *parse_refresh(Document *d,const char *value,guint *delay){
    if(!value||!*value||strlen(value)>LILT_MAX_URI)return NULL;
    const char *p=skip_space(value);
    if(!g_ascii_isdigit(*p)&&*p!='.')return NULL;
    guint seconds=0;
    while(g_ascii_isdigit(*p)){
        seconds=seconds*10+(*p++-'0');
        if(seconds>3600)return NULL;
    }
    while(*p=='.'||g_ascii_isdigit(*p))p++;
    if(*p&&!g_ascii_isspace(*p)&&*p!=';'&&*p!=',')return NULL;
    p=skip_space(p);
    if(*p==';'||*p==',')p=skip_space(p+1);
    if(!g_ascii_strncasecmp(p,"url",3)){
        const char *eq=skip_space(p+3);
        if(*eq=='=')p=skip_space(eq+1);
    }
    char quote=(*p=='\''||*p=='"')?*p++:0;
    const char *end=quote?strchr(p,quote):NULL;
    char *path=end?g_strndup(p,end-p):g_strdup(p);
    g_strstrip(path);
    char *url=*path?resolve_url(d->base,path):NULL;
    g_free(path);
    if(!url)return NULL;
    if(!same_origin(d->url,url)||!strcmp(d->url,url)){
        g_free(url);return NULL;
    }
    *delay=seconds;
    return url;
}
char *document_refresh(Document *d,const char *header,guint *delay){
    if(!d||!delay||(!g_str_has_prefix(d->url,"https://")&&!g_str_has_prefix(d->url,"http://")))return NULL;
    char *result=parse_refresh(d,header,delay);
    for(guint i=0;i<d->nodes->len&&!result;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!tag(n,"meta")||g_ascii_strcasecmp(attr(n,"http-equiv"),"refresh"))continue;
        gboolean inert=FALSE;
        for(Node *p=n->parent;p;p=p->parent)if(tag(p,"template")||tag(p,"svg")||tag(p,"iframe")){inert=TRUE;break;}
        if(!inert)result=parse_refresh(d,attr(n,"content"),delay);
    }
    return result;
}
char *address_target(const char *text){
    if(!text||strlen(text)>LILT_MAX_URI)return NULL;
    const char *p=skip_space(text);
    if(*p!='?')return navigation_url(NULL,text);
    /* Deliberate '?' prefix. No suggestions or automatic transmission of
     * non-URLs, file names, malformed private addresses or pasted text. */
    p=skip_space(p+1);
    if(!*p||!g_utf8_validate(p,-1,NULL))return NULL;
    char *escaped=g_uri_escape_string(p,NULL,FALSE);
    if(!escaped)return NULL;
    char *url=g_strconcat("https://www.google.com/search?q=",escaped,NULL);
    g_free(escaped);
    if(strlen(url)>LILT_MAX_URI)g_clear_pointer(&url,g_free);
    return url;
}
