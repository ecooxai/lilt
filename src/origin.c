#include "lilt.h"
#include <string.h>

static GMutex origin_lock;
static guint64 document_counter;

static gboolean normalize(const char *url,char *out,gsize limit){
    if(!url||!*url||strlen(url)>LILT_MAX_URI||strpbrk(url,"\\\r\n\t"))return FALSE;
    GUri *uri=g_uri_parse(url,G_URI_FLAGS_ENCODED,NULL);
    if(!uri)return FALSE;
    const char *scheme=g_uri_get_scheme(uri),*raw=g_uri_get_host(uri);
    gboolean ok=FALSE;
    GInetAddress *address=NULL;
    char *ascii=NULL,*host=NULL;
    int port=g_uri_get_port(uri);
    if(!scheme||!raw||!*raw||g_uri_get_userinfo(uri)||port>65535||strpbrk(raw,"% /?#@"))goto out;
    gboolean tls=!g_ascii_strcasecmp(scheme,"https");
    if(!tls&&g_ascii_strcasecmp(scheme,"http"))goto out;
    address=g_inet_address_new_from_string(raw);
    if(address){
        ascii=g_inet_address_to_string(address);
        host=g_inet_address_get_family(address)==G_SOCKET_FAMILY_IPV6?
            g_strdup_printf("[%s]",ascii):g_strdup(ascii);
    }else{
        if(strchr(raw,':'))goto out;
        ascii=g_hostname_to_ascii(raw);
        if(!ascii||!*ascii||strlen(ascii)>254)goto out;
        for(char *p=ascii;*p;p++)
            if(!g_ascii_isalnum(*p)&&*p!='-'&&*p!='.'&&*p!='_')goto out;
        host=g_ascii_strdown(ascii,-1);
    }
    gboolean def=port<0||port==(tls?443:80);
    char extra[12]="";
    if(!def)g_snprintf(extra,sizeof extra,":%u",(guint)port);
    int count=g_snprintf(out,limit,"%s://%s%s",tls?"https":"http",host,extra);
    ok=count>0&&(gsize)count<limit;
out:
    g_free(host);g_free(ascii);g_clear_object(&address);g_uri_unref(uri);
    return ok;
}

void origin_init(LiltOrigin *out,const char *url){
    *out=(LiltOrigin){0};
    g_mutex_lock(&origin_lock);
    do out->document_id=++document_counter;while(!out->document_id);
    g_mutex_unlock(&origin_lock);
    if(!normalize(url,out->tuple,sizeof out->tuple))*out->tuple=0;
}
gboolean origin_same(const LiltOrigin *a,const LiltOrigin *b){
    if(!a||!b||!a->document_id||!b->document_id)return FALSE;
    if(!a->tuple[0]||!b->tuple[0])return !a->tuple[0]&&!b->tuple[0]&&a->document_id==b->document_id;
    return !strcmp(a->tuple,b->tuple);
}
gboolean origin_allows(const LiltOrigin *site,const char *url){
    char other[sizeof site->tuple];
    return site&&site->document_id&&site->tuple[0]&&normalize(url,other,sizeof other)&&!strcmp(site->tuple,other);
}
gboolean same_origin(const char *a,const char *b){
    char x[sizeof ((LiltOrigin *)0)->tuple],y[sizeof x];
    return normalize(a,x,sizeof x)&&normalize(b,y,sizeof y)&&!strcmp(x,y);
}
const char *origin_string(const LiltOrigin *site){
    return site&&site->document_id&&site->tuple[0]?site->tuple:"null";
}
