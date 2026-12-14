#define _XOPEN_SOURCE 700
#include "lilt.h"
#include "identity.h"
#include "controls.h"
#include <libsoup/soup.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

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
char *navigation_url(const char *base,const char *uri){
    if(!uri||strlen(uri)>LILT_MAX_URI)return NULL;
    char *s=g_strdup(uri);g_strstrip(s);char *url=NULL;
    if(!*s)url=g_strdup("about:home");
    else if(base)url=resolve_url(base,s);
    else if(!strcmp(s,"about:home")||!strcmp(s,"about:blank")||web(s)||local(s))url=resolve_url(NULL,s);
    else if(g_path_is_absolute(s)||g_str_has_prefix(s,"./")||g_file_test(s,G_FILE_TEST_IS_REGULAR)){
        char *path=g_canonicalize_filename(s,NULL);url=g_filename_to_uri(path,NULL,NULL);g_free(path);
    } else if(!strstr(s,"://") && (!strchr(s,':')||g_ascii_isdigit(strchr(s,':')[1])) && !strchr(s,' ')){
        char *u=g_strconcat("https://",s,NULL);url=resolve_url(NULL,u);g_free(u);
    }
    g_free(s);return url;
}
void free_response(Response *r){
    if(!r)return;
    g_free(r->url);g_free(r->mime);g_free(r->refresh);g_free(r->csp);g_clear_pointer(&r->body,g_bytes_unref);g_free(r);
}
static GBytes *read_bounded(GInputStream *stream,gsize limit,GCancellable *c,GError **err){
    GByteArray *b=g_byte_array_sized_new(8192);
    guint8 buf[16384];gssize n;
    while((n=g_input_stream_read(stream,buf,sizeof buf,c,err))>0){
        if(b->len+(gsize)n>limit){
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE,limit==LILT_MAX_BODY?"Document exceeds the 4 MiB limit":
                limit==16u*1024u*1024u?"Clip exceeds the 16 MiB limit":"Resource exceeds its byte budget");
            g_byte_array_unref(b);return NULL;
        }
        g_byte_array_append(b,buf,(guint)n);
    }
    if(n<0){g_byte_array_unref(b);return NULL;}
    return g_byte_array_free_to_bytes(b);
}
gboolean safe_child(const char *base,const char *url){
    if(web(base))return web(url)&&same_origin(base,url);
    if(!local(base)||!local(url))return FALSE;
    char *a=g_filename_from_uri(base,NULL,NULL),*b=g_filename_from_uri(url,NULL,NULL);
    char *ra=a?realpath(a,NULL):NULL,*rb=b?realpath(b,NULL):NULL;
    gboolean ok=FALSE;
    if(ra&&rb){
        char *dir=g_path_get_dirname(ra);
        ok=g_str_has_prefix(rb,dir) && rb[strlen(dir)]=='/';
        g_free(dir);
    }
    g_free(a);g_free(b);free(ra);free(rb);
    return ok;
}
/* The HTTP transport must use the serialized path/query too. Parsing a
 * complete URI in libsoup alone would decode unreserved escapes again.
 * Split at literal delimiters only, never at encoded %3F, %23 or %2F. */
static SoupMessage *web_get(const char *url){
    char authority[sizeof ((LiltOrigin *)0)->tuple];
    if(!origin_authority(url,authority,sizeof authority))return NULL;
    const char *tail=uri_tail(url),*hash=tail+strcspn(tail,"#");
    const char *sep=memchr(tail,'?',(gsize)(hash-tail));
    for(const unsigned char *c=(const unsigned char *)tail;c<(const unsigned char *)hash;c++)
        if(*c<=0x20||*c==0x7f)return NULL;
    GUri *base=g_uri_parse(authority,G_URI_FLAGS_NONE,NULL);
    if(!base)return NULL;
    char *path=g_strndup(tail,(gsize)((sep?sep:hash)-tail));
    char *query=sep?g_strndup(sep+1,(gsize)(hash-sep-1)):NULL;
    GUri *uri=g_uri_build(SOUP_HTTP_URI_FLAGS,g_uri_get_scheme(base),NULL,
        g_uri_get_host(base),g_uri_get_port(base),*path?path:"/",query,NULL);
    SoupMessage *msg=uri?soup_message_new_from_uri("GET",uri):NULL;
    if(uri)g_uri_unref(uri);
    g_uri_unref(base);g_free(path);g_free(query);return msg;
}
static Response *request(const char *uri,const char *resource_owner,gsize limit,SoupSession *session,GCancellable *c,GError **err){
    if(resource_owner&&!safe_child(resource_owner,uri)){
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Resource outside its document origin");
        return NULL;
    }
    Response *r=g_new0(Response,1);r->url=g_strdup(uri);r->status=200;
    if(!strcmp(uri,"about:home")||!strcmp(uri,"about:blank")){
        const char *p=!strcmp(uri,"about:home")?start_page:"<body></body>";
        r->mime=g_strdup("text/html");r->body=g_bytes_new_static(p,strlen(p));return r;
    }
    if(local(uri)){
        char *filename=g_filename_from_uri(uri,NULL,err);
        if(!filename)goto fail;
        if(!g_file_test(filename,G_FILE_TEST_IS_REGULAR)){
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NOT_FOUND,"Not a readable regular file");g_free(filename);goto fail;
        }
        GFile *f=g_file_new_for_path(filename);GFileInputStream *is=g_file_read(f,c,err);
        g_object_unref(f);
        if(is){r->body=read_bounded(G_INPUT_STREAM(is),limit,c,err);g_object_unref(is);}
        char *kind=g_content_type_guess(filename,NULL,0,NULL);
        r->mime=g_content_type_get_mime_type(kind);g_free(kind);
        if(g_str_has_suffix(filename,".html")||g_str_has_suffix(filename,".htm")){
            g_free(r->mime);r->mime=g_strdup("text/html");
        }else if(g_str_has_suffix(filename,".xht")||g_str_has_suffix(filename,".xhtml")){
            g_free(r->mime);r->mime=g_strdup("application/xhtml+xml");
        }
        g_free(filename);
        if(r->body)return r;
        goto fail;
    }
    if(!web(uri)){g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT,"Expected HTTP or HTTPS");goto fail;}
    for(int i=0;i<6;i++){
        SoupMessage *msg=web_get(r->url);
        if(!msg){g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT,"Invalid URL");goto fail;}
        soup_message_set_flags(msg,SOUP_MESSAGE_NO_REDIRECT);
        SoupMessageHeaders *req=soup_message_get_request_headers(msg);
        soup_message_headers_replace(req,"Accept",resource_owner?"*/*":"text/html, application/xhtml+xml, text/plain;q=0.9");
        GInputStream *is=soup_session_send(session,msg,c,err);
        if(!is){g_object_unref(msg);goto fail;}
        SoupMessageHeaders *headers=soup_message_get_response_headers(msg);
        r->status=(long)soup_message_get_status(msg);
        const char *loc=soup_message_headers_get_one(headers,"Location");
        if(loc && (r->status==301||r->status==302||r->status==303||r->status==307||r->status==308)){
            char *next=resolve_url(r->url,loc);
            g_object_unref(is);g_object_unref(msg);
            if(!next || !web(next) || (resource_owner&&!safe_child(resource_owner,next)) ||
                (g_str_has_prefix(r->url,"https:")&&!g_str_has_prefix(next,"https:"))){
                g_free(next);g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Unsafe redirect refused");goto fail;
            }
            g_free(r->url);r->url=next;continue;
        }
        const char *mime=soup_message_headers_get_content_type(headers,NULL);
        r->mime=g_strdup(mime?mime:"text/plain");
        const char *policy=soup_message_headers_get_list(headers,"Content-Security-Policy");
        if(policy)r->csp=g_strdup(strlen(policy)<=4096?policy:"unsupported");
        const char *refresh=soup_message_headers_get_one(headers,"Refresh");
        if(!resource_owner&&refresh&&strlen(refresh)<=LILT_MAX_URI)r->refresh=g_strdup(refresh);
        r->body=read_bounded(is,limit,c,err);g_object_unref(is);g_object_unref(msg);
        if(!r->body)goto fail;
        return r;
    }
    g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_TOO_MANY_LINKS,"Too many redirects");
fail:
    free_response(r);return NULL;
}
static SoupSession *new_session(void){
    return soup_session_new_with_options("timeout",12u,"user-agent",ua_current(),NULL);
}
Response *fetch(const char *url,GCancellable *c,GError **err){
    if(!url){g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT,"Unsupported address");return NULL;}
    SoupSession *session=new_session();
    Response *r=request(url,NULL,LILT_MAX_BODY,session,c,err);g_object_unref(session);return r;
}
Response *fetch_clip(const char *owner,const char *url,GCancellable *cancel,GError **err){
    if(!owner||!url||!safe_child(owner,url)||!clip_source_allowed(owner)){
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Blocked non-local video.");return NULL;
    }
    SoupSession *session=new_session();
    Response *r=request(url,owner,16u*1024*1024,session,cancel,err);g_object_unref(session);
    if(!r)return NULL;
    if(r->status!=200||(g_ascii_strcasecmp(r->mime,"video/mp4")&&g_ascii_strcasecmp(r->mime,"video/webm"))){
        free_response(r);g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Expected WebM or MP4 video.");return NULL;
    }
    return r;
}
static void limit_pix(GdkPixbufLoader *loader,int w,int h,gboolean *deny){
    if(w<=0||h<=0||w>4096||h>4096||(guint64)w*(guint64)h>4000000){
        *deny=TRUE;gdk_pixbuf_loader_set_size(loader,1,1);
    }
}
static GdkPixbuf *image_decode(Response *r){
    const char *type=NULL;gsize n;const guint8 *buf=g_bytes_get_data(r->body,&n);
    if(n>=8&&!memcmp(buf,"\x89PNG\r\n\x1a\n",8))type="png";
    else if(n>=3&&buf[0]==255&&buf[1]==216&&buf[2]==255)type="jpeg";
    if(!type)return NULL;
    GdkPixbufLoader *loader=gdk_pixbuf_loader_new_with_type(type,NULL);
    if(!loader)return NULL;
    gboolean deny=FALSE;g_signal_connect(loader,"size-prepared",G_CALLBACK(limit_pix),&deny);
    gboolean ok=gdk_pixbuf_loader_write(loader,buf,n,NULL);
    ok=gdk_pixbuf_loader_close(loader,NULL)&&ok;
    GdkPixbuf *p=ok&&!deny?gdk_pixbuf_loader_get_pixbuf(loader):NULL;
    if(p)g_object_ref(p);
    g_object_unref(loader);return p;
}
#include "local_script.h"
void load_resources(Document *doc,GCancellable *c){
    local_programs(doc,c);
    SoupSession *session=new_session();soup_session_set_timeout(session,4);
    int count=0;size_t bytes=0,pixels=0;gint64 deadline=g_get_monotonic_time()+5*G_TIME_SPAN_SECOND;
    for(guint i=0;i<doc->nodes->len&&count<16 && bytes<8*1024*1024&&pixels<5000000;i++){
        if(g_get_monotonic_time()>deadline||g_cancellable_is_cancelled(c))break;
        Node *n=g_ptr_array_index(doc->nodes,i);
        gboolean sheet=tag(n,"link")&&!g_ascii_strcasecmp(attr(n,"rel"),"stylesheet");
        gboolean video=tag(n,"video");
        if(!sheet&&!video&&!tag(n,"img"))continue;
        const char *rel=attr(n,sheet?"href":video?"poster":"src");
        if(!*rel)continue;
        char *url=resolve_url(doc->base,rel);
        if(!url||!(web(doc->url)?origin_allows(&doc->origin,url):safe_child(doc->url,url))){
            g_free(url);continue;
        }
        count++;
        Response *r=request(url,doc->url,LILT_MAX_BODY,session,c,NULL);g_free(url);
        if(!r)continue;
        gsize len=g_bytes_get_size(r->body);bytes+=len;
        if(sheet&&r->status==200&&len&&len<=262144&&(!web(r->url)||!strcmp(r->mime,"text/css"))){
            char *css=g_utf8_make_valid(g_bytes_get_data(r->body,NULL),len);add_sheet(doc,n,css);g_free(css);
        }else if(!sheet && r->status==200){
            n->pix=image_decode(r);
            if(n->pix){doc->image_count++;pixels+=(size_t)gdk_pixbuf_get_width(n->pix)*gdk_pixbuf_get_height(n->pix);}
        }
        free_response(r);
    }
    g_object_unref(session);
}

