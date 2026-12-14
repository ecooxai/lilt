#ifndef LILT_URL_CORE_H
#define LILT_URL_CORE_H
/* Identical HTTP(S) serialization in the application and script worker.
 * No application state, transport, storage or permission checks here.
 * The returned UTF-8 string is owned by the caller. */
#include "origin.h"
#include <gio/gio.h>
#include <string.h>

static gboolean web(const char *url){
    return !g_ascii_strncasecmp(url,"https://",8)||!g_ascii_strncasecmp(url,"http://",7);
}
static gboolean local(const char *url){return !g_ascii_strncasecmp(url,"file:///",8);}
/* Relative URI merging must not decode the spelling of escaped path
 * octets. GLib normalizes unreserved characters, so shield existing escapes
 * during merging and then remove just that layer. Only standalone "." or
 * ".." segments normalize before the merge, never query or fragment data. */
static const char *uri_tail(const char *uri){
    const char *p=uri,*scheme=g_uri_peek_scheme(uri);
    if(scheme)p+=strlen(scheme)+1;
    if(p[0]=='/'&&p[1]=='/'){p+=2;p+=strcspn(p,"/?#");}
    return p;
}
static gboolean escaped(const char *p){
    return *p=='%'&&g_ascii_isxdigit(p[1])&&g_ascii_isxdigit(p[2]);
}
static void append_protected(GString *out,const char *p,const char *end){
    while(p<end){
        if(end-p>=3&&escaped(p)){
            g_string_append(out,"%25");g_string_append_len(out,p+1,2);p+=3;
        }else g_string_append_c(out,*p++);
    }
}
static char *protect_url(const char *uri){
    if(!uri)return NULL;
    const char *p=uri_tail(uri);
    GString *out=g_string_new_len(uri,p-uri);
    while(*p&&*p!='?'&&*p!='#'){
        if(*p=='/'){g_string_append_c(out,*p++);continue;}
        const char *end=p+strcspn(p,"/?#"),*q=p;
        guint dots=0;
        while(q<end&&dots<2){
            if(*q=='.')q++;
            else if(end-q>=3&&!g_ascii_strncasecmp(q,"%2e",3))q+=3;
            else break;
            dots++;
        }
        if(q==end&&dots)g_string_append(out,dots==2?"..":".");
        else append_protected(out,p,end);
        p=end;
    }
    append_protected(out,p,p+strlen(p));
    return g_string_free(out,FALSE);
}
static char *web_serialize(const char *absolute){
    const char *tail=uri_tail(absolute);
    if(tail-absolute>=LILT_MAX_URI)return NULL;
    char host[sizeof ((LiltOrigin *)0)->tuple];
    char *authority=g_strndup(absolute,(gsize)(tail-absolute));
    gboolean ok=origin_authority(authority,host,sizeof host);g_free(authority);
    if(!ok)return NULL;
    GString *out=g_string_new(host);
    if(*tail!='/')g_string_append_c(out,'/');
    for(const char *p=tail;*p;p++){
        if(!strncmp(p,"%25",3)&&g_ascii_isxdigit(p[3])&&g_ascii_isxdigit(p[4])){
            g_string_append_c(out,'%');g_string_append_len(out,p+3,2);p+=4;
        }else g_string_append_c(out,*p);
    }
    if(out->len>LILT_MAX_URI){g_string_free(out,TRUE);return NULL;}
    return g_string_free(out,FALSE);
}
char *resolve_url(const char *base,const char *uri){
    if(!uri||strlen(uri)>LILT_MAX_URI||(base&&strlen(base)>LILT_MAX_URI))return NULL;
    if(!strcmp(uri,"about:home") || !strcmp(uri,"about:blank"))return g_strdup(uri);
    gboolean http=web(uri)||(base&&web(base));
    char *b=http?protect_url(base):NULL,*u=http?protect_url(uri):NULL;
    char *abs=g_uri_resolve_relative(b?b:base,u?u:uri,G_URI_FLAGS_PARSE_RELAXED|G_URI_FLAGS_ENCODED,NULL);
    g_free(b);g_free(u);
    if(!abs)return NULL;
    if(web(abs)){
        char *out=web_serialize(abs);g_free(abs);return out;
    }
    if(strlen(abs)>LILT_MAX_URI||!local(abs)||(base&&!local(base))){g_free(abs);return NULL;}
    GUri *parsed=g_uri_parse(abs,G_URI_FLAGS_ENCODED,NULL);
    if(!parsed||g_uri_get_userinfo(parsed)){g_free(abs);abs=NULL;}
    if(parsed)g_uri_unref(parsed);
    return abs;
}
#endif
