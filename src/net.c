#define _XOPEN_SOURCE 700
#include "lilt.h"
#include "identity.h"
#include "controls.h"
#include "resource_budget.h"
#include "page_source.h"
#include "worker_io.h"
#include "raster_wire.h"
#include "capture_policy.h"
#include <libsoup/soup.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "url_core.h"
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
/* Keep the value boundaries reported by libsoup, not just the policy
 * list. A single field may itself contain commas. No individual value is
 * authority to execute code; scripts still require separate admission.
 * This is a post-HTTP-parser snapshot, not a copy of raw wire whitespace. */
_Static_assert(LILT_MAX_CSP_BYTES<=G_MAXUINT16&&LILT_MAX_CSP_FIELDS<=G_MAXUINT8,
               "CSP field map type too small");
static void enforced_fields(Response *r,SoupMessageHeaders *headers){
    const char *name,*value;
    SoupMessageHeadersIter it;
    GString *joined=NULL;
    soup_message_headers_iter_init(&it,headers);
    while(soup_message_headers_iter_next(&it,&name,&value)){
        if(g_ascii_strcasecmp(name,"Content-Security-Policy"))continue;
        if(!joined)joined=g_string_new(NULL);
        gsize n=strlen(value),sep=r->csp_count?2u:0u;
        if(r->csp_count>=LILT_MAX_CSP_FIELDS||n>LILT_MAX_CSP_BYTES||
           joined->len+sep>LILT_MAX_CSP_BYTES-n){
            /* Never pass an incomplete prefix as an enforceable list. */
            g_string_free(joined,TRUE);
            memset(r->csp_ends,0,sizeof r->csp_ends);
            r->csp_count=0;r->csp_dropped=1;
            r->csp=g_strdup("default-src 'none'; script-src 'none'; base-uri 'none'; form-action 'none'");
            return;
        }
        if(sep)g_string_append(joined,", ");
        g_string_append_len(joined,value,(gssize)n);
        r->csp_ends[r->csp_count++]=(guint16)joined->len;
    }
    if(joined)r->csp=g_string_free(joined,FALSE);
}
/* Return a caller-owned, ordered, NULL-terminated snapshot on demand.
 * A synthetic joined string, an overflow policy and an absent header have
 * no field map and never masquerade as an authentic list. An empty HTTP
 * field is one present empty string, not a missing or invented layer. */
GStrv response_policy_fields(const Response *r){
    if(!r||r->csp_dropped||!r->csp||!r->csp_count||r->csp_count>LILT_MAX_CSP_FIELDS)return NULL;
    const gsize total=strlen(r->csp);
    if(total>LILT_MAX_CSP_BYTES||r->csp_ends[r->csp_count-1]!=total)return NULL;
    gsize start=0;
    g_auto(GStrv) out=g_new0(gchar *,r->csp_count+1);
    for(guint k=0;k<r->csp_count;k++){
        gsize end=r->csp_ends[k];
        if(start>end||end>total)return NULL;
        if(k+1<r->csp_count&&(total-end<2||memcmp(r->csp+end,", ",2)))return NULL;
        out[k]=g_strndup(r->csp+start,end-start);
        start=end+2;
    }
    return g_steal_pointer(&out);
}
static GBytes *read_bounded(GInputStream *stream,gsize limit,GCancellable *c,GError **err,ResourceBudget *budget){
    GByteArray *b=g_byte_array_sized_new(8192);
    guint8 buf[16384];gssize n;
    for(;;){
        /* Charge decoded bytes as they arrive. A failed response has still
         * consumed capacity. At the exact limit probe one byte for EOF. */
        gsize available=limit-b->len;
        if(budget)available=MIN(available,budget->left);
        n=g_input_stream_read(stream,buf,MIN(sizeof buf,available+1),c,err);
        if(n<=0)break;
        if(!budget_charge(budget,(gsize)n)||(gsize)n>available){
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
/* Credential-free CORS GETs require an explicit host-selected destination
 * owner and a serialized initiator. Check each response before reading its
 * body or following a redirect. Never accept an origin list/duplicates. */
static gboolean cors_response(SoupMessageHeaders *headers,const char *origin){
    SoupMessageHeadersIter it;
    const char *name,*value;gboolean seen=FALSE;
    soup_message_headers_iter_init(&it,headers);
    while(soup_message_headers_iter_next(&it,&name,&value)){
        if(g_ascii_strcasecmp(name,"Access-Control-Allow-Origin"))continue;
        if(seen||(strcmp(value,"*")&&strcmp(value,origin)))return FALSE;
        seen=TRUE;
    }
    return seen;
}
/* The calling document still owns policy, cancellation and aggregate limits.
 * This transport primitive accepts one closed byte interval. A server that
 * ignores it is not a source of a validated segment, even if the bytes fit. */
typedef struct {guint32 first,last,total,ceiling;char etag[96];} ByteInterval;
static gboolean validate_interval(SoupMessageHeaders *h,ByteInterval *range){
    goffset first=0,last=0,total=0;
    const char *raw=soup_message_headers_get_list(h,"Content-Range");
    if(!raw||strchr(raw,',')||soup_message_headers_get_one(h,"Content-Encoding")||
       !soup_message_headers_get_content_range(h,&first,&last,&total)||total<1||
       total>range->ceiling||first!=range->first||last!=MIN((goffset)range->last,total-1)||
       first>last)return FALSE;
    goffset reported=soup_message_headers_get_content_length(h);
    if(reported>=0&&reported!=last-first+1)return FALSE;
    /* Preserve a validated, strong ASCII representation tag when available.
     * A missing/weak tag is not a reason to reject an independent fetch.
     * The player decides whether two responses belong to the same object. */
    const char *tag=soup_message_headers_get_list(h,"ETag");
    if(tag&&*tag=='"'){
        gsize n=strlen(tag);
        gboolean strong=n>=2&&n<sizeof range->etag&&tag[n-1]=='"';
        for(gsize i=1;strong&&i+1<n;i++)
            if(tag[i]<=0x20||tag[i]=='"'||tag[i]>=0x7f)strong=FALSE;
        if(strong)memcpy(range->etag,tag,n+1);
    }
    range->total=(guint32)total;
    return TRUE;
}
static Response *request_interval(const char *uri,const char *resource_owner,gsize limit,
        SoupSession *session,GCancellable *c,GError **err,const char *origin,ResourceBudget *budget,
        ByteInterval *range){
    if(range&&(!resource_owner||!budget||origin||!web(uri)||!web(resource_owner)||
       range->last<range->first||range->last>=range->ceiling||
       range->last-range->first>=limit))return NULL;
    if(budget){
        if(!budget_open(budget))return NULL;
        c=budget->cancel;
    }
    if(origin){
        char tuple[320];
        if(!resource_owner||!web(resource_owner)||!origin_authority(origin,tuple,sizeof tuple)||
           strcmp(tuple,origin)||(g_str_has_prefix(origin,"https:")&&!g_str_has_prefix(uri,"https:"))){
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Invalid CORS context");
            return NULL;
        }
    }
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
        if(is){r->body=read_bounded(G_INPUT_STREAM(is),limit,c,err,budget);g_object_unref(is);}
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
        if(budget){
            if(!budget_open(budget))goto fail;
            budget->hops--;
        }
        SoupMessage *msg=web_get(r->url);
        if(!msg){g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT,"Invalid URL");goto fail;}
        soup_message_set_flags(msg,SOUP_MESSAGE_NO_REDIRECT);
        SoupMessageHeaders *req=soup_message_get_request_headers(msg);
        if(range){
            soup_message_headers_replace(req,"Accept-Encoding","identity");
            soup_message_headers_set_range(req,range->first,range->last);
        }
        if(origin)soup_message_headers_replace(req,"Origin",origin);
        soup_message_headers_replace(req,"Accept",resource_owner?"*/*":"text/html, application/xhtml+xml, text/plain;q=0.9");
        GInputStream *is=soup_session_send(session,msg,c,err);
        if(!is){g_object_unref(msg);goto fail;}
        SoupMessageHeaders *headers=soup_message_get_response_headers(msg);
        if(origin&&!cors_response(headers,origin)){
            g_object_unref(is);g_object_unref(msg);
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Response origin not authorized");
            goto fail;
        }
        r->status=(long)soup_message_get_status(msg);
        const char *loc=soup_message_headers_get_one(headers,"Location");
        if(loc && (r->status==301||r->status==302||r->status==303||r->status==307||r->status==308)){
            /* Never dispatch a redirect as a resource. Conservatively
             * debit declared redirect body sizes even though we discard it. */
            goffset advertised=soup_message_headers_get_content_length(headers);
            gboolean allowed=advertised<=0||budget_charge(budget,(guint64)advertised);
            char *next=allowed?resolve_url(r->url,loc):NULL;
            g_object_unref(is);g_object_unref(msg);
            if(!next || !web(next) || (resource_owner&&!safe_child(resource_owner,next)) ||
                (g_str_has_prefix(r->url,"https:")&&!g_str_has_prefix(next,"https:"))){
                g_free(next);g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Unsafe redirect refused");goto fail;
            }
            g_free(r->url);r->url=next;continue;
        }
        if(range){
            if(r->status!=206||!validate_interval(headers,range)){
                g_object_unref(is);g_object_unref(msg);
                g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Unconfirmed content range");
                goto fail;
            }
            limit=MIN(range->last,range->total-1)-range->first+1;
        }
        const char *mime=soup_message_headers_get_content_type(headers,NULL);
        r->mime=g_strdup(mime?mime:"text/plain");
        enforced_fields(r,headers);
        if(!g_ascii_strcasecmp(r->mime,"text/html")||!g_ascii_strcasecmp(r->mime,"application/xhtml+xml"))
            capture_header(r,soup_message_headers_get_list(headers,"Permissions-Policy"));
        const char *refresh=soup_message_headers_get_one(headers,"Refresh");
        if(!resource_owner&&refresh&&strlen(refresh)<=LILT_MAX_URI)r->refresh=g_strdup(refresh);
        r->body=read_bounded(is,limit,c,err,budget);g_object_unref(is);g_object_unref(msg);
        if(!r->body||(range&&g_bytes_get_size(r->body)!=limit))goto fail;
        return r;
    }
    g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_TOO_MANY_LINKS,"Too many redirects");
fail:
    free_response(r);return NULL;
}
static Response *request_with_origin(const char *uri,const char *resource_owner,gsize limit,
        SoupSession *session,GCancellable *c,GError **err,const char *origin,ResourceBudget *budget){
    return request_interval(uri,resource_owner,limit,session,c,err,origin,budget,NULL);
}
static Response *request(const char *uri,const char *resource_owner,gsize limit,SoupSession *session,GCancellable *c,GError **err){
    return request_with_origin(uri,resource_owner,limit,session,c,err,NULL,NULL);
}
static SoupSession *new_session(void){
    return soup_session_new_with_options("timeout",12u,"user-agent",ua_current(),NULL);
}
/* This is an aggregate deadline covering redirects, connection and body
 * reads. Soup's inactivity timeout alone cannot bound a slow response.
 * Cancel the child, never its caller or a sibling navigation. */
static Response *top_request(SoupSession *session,const char *url,const char *owner,
                             gsize bytes,gint64 timeout,GCancellable *parent,GError **err){
    if(!url){g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT,"Unsupported address");return NULL;}
    if(g_cancellable_set_error_if_cancelled(parent,err))return NULL;
    if(!web(url))return request(url,owner,bytes,session,parent,err);
    ResourceBudget budget;
    budget_start(&budget,parent,timeout,bytes,6);
    Response *r=request_with_origin(url,owner,bytes,session,parent,err,NULL,&budget);
    if(!budget_finish(&budget)){
        free_response(r);
        if(err)g_clear_error(err);
        if(!g_cancellable_set_error_if_cancelled(parent,err))
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_TIMED_OUT,"Page load deadline reached");
        return NULL;
    }
    if(!r&&err&&!*err)g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Page load budget exhausted");
    return r;
}
Response *page_open(PageSource *p,const char *url,GCancellable *cancel,GError **err){
    p->session=new_session();
    p->response=top_request(p->session,url,NULL,LILT_MAX_BODY,20*G_TIME_SPAN_SECOND,cancel,err);
    return p->response;
}
void page_close(PageSource *p){
    g_clear_pointer(&p->response,free_response);
    g_clear_object(&p->session);
}
Response *fetch(const char *url,GCancellable *c,GError **err){
    PageSource p={0};
    page_open(&p,url,c,err);
    Response *r=g_steal_pointer(&p.response);
    page_close(&p);return r;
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
/* The parent only recognizes signatures and validates immutable RGBA bytes.
 * No image loader is ever called with compressed resource data in the GUI.
 * A missing, canceled or incompatible decoder omits the image. */
static GdkPixbuf *image_decode(Response *r,GCancellable *cancel,size_t left){
    gsize n=0;const guint8 *buf=g_bytes_get_data(r->body,&n);
    guint format=raster_format(buf,n);
    if(!format||!left||n>RASTER_INPUT||g_cancellable_is_cancelled(cancel))return NULL;
    g_autoptr(GSubprocess) proc=local_worker("lilt-raster",NULL);
    if(!proc)return NULL;
    RasterHello hello={0};
    RasterRequest req={RASTER_ABI,format,(uint32_t)n,(uint32_t)MIN(left,RASTER_PIXELS)};
    RasterReply reply={0};
    gboolean ok=read_worker(proc,&hello,sizeof hello,cancel)&&hello.abi==RASTER_ABI&&
        hello.limit==RASTER_INPUT&&hello.side==RASTER_SIDE&&hello.pixels==RASTER_PIXELS&&
        write_pipe(proc,&req,sizeof req,cancel)&&write_pipe(proc,buf,n,cancel);
    g_output_stream_close(g_subprocess_get_stdin_pipe(proc),NULL,NULL);
    if(ok)ok=read_worker(proc,&reply,sizeof reply,cancel)&&raster_reply_ok(&reply,&req);
    g_autofree guint8 *data=ok?g_try_malloc(reply.bytes):NULL;
    guint8 tail;
    if(!data||!read_worker(proc,data,reply.bytes,cancel)||
       g_input_stream_read(g_subprocess_get_stdout_pipe(proc),&tail,1,cancel,NULL)!=0||
       !g_subprocess_wait_check(proc,cancel,NULL)||g_cancellable_is_cancelled(cancel)){
        g_subprocess_force_exit(proc);return NULL;
    }
    g_autoptr(GBytes) bytes=g_bytes_new_take(g_steal_pointer(&data),reply.bytes);
    return gdk_pixbuf_new_from_bytes(bytes,GDK_COLORSPACE_RGB,TRUE,8,reply.width,reply.height,4*reply.width);
}
#include "local_script.h"
static void resources_with_session(Document *doc,GCancellable *c,SoupSession *session){
    local_programs(doc,c);
    int count=0;size_t pixels=0;ResourceBudget budget={0};
    for(guint i=0;i<doc->nodes->len&&count<16&&pixels<5000000;i++){
        if(g_cancellable_is_cancelled(c)||(budget.cancel&&!budget_open(&budget)))break;
        Node *n=g_ptr_array_index(doc->nodes,i);
        if(template_content(n))continue;
        gboolean sheet=tag(n,"link")&&!g_ascii_strcasecmp(attr(n,"rel"),"stylesheet");
        gboolean video=tag(n,"video");
        if(!sheet&&!video&&!tag(n,"img"))continue;
        const char *rel=attr(n,sheet?"href":video?"poster":"src");
        if(!*rel)continue;
        char *url=resolve_url(doc->base,rel);
        if(!url||!(web(doc->url)?origin_allows(&doc->origin,url):safe_child(doc->url,url))||
           !policy_url(doc,sheet?CSP_STYLE_ELEM:CSP_IMAGE,url)){
            g_free(url);continue;
        }
        if(!budget.cancel)budget_start(&budget,c,5*G_TIME_SPAN_SECOND,8*1024*1024,32);
        count++;
        Response *r=request_with_origin(url,doc->url,sheet?262144:LILT_MAX_BODY,session,c,NULL,NULL,&budget);
        g_free(url);
        if(!r)continue;
        gsize len=g_bytes_get_size(r->body);
        if(sheet&&r->status==200&&len&&len<=262144&&(!web(r->url)||!strcmp(r->mime,"text/css"))){
            char *css=g_utf8_make_valid(g_bytes_get_data(r->body,NULL),len);add_sheet(doc,n,css);g_free(css);
        }else if(!sheet && r->status==200){
            n->pix=image_decode(r,budget.cancel,5000000u-pixels);
            if(n->pix){doc->image_count++;pixels+=(size_t)gdk_pixbuf_get_width(n->pix)*gdk_pixbuf_get_height(n->pix);}
        }
        free_response(r);
    }
    if(budget.cancel)budget_finish(&budget);
}
void page_resources(PageSource *p,Document *doc,GCancellable *c){
    if(!p->session||!p->response||!doc||g_cancellable_is_cancelled(c))return;
    resources_with_session(doc,c,p->session);
}
void load_resources(Document *doc,GCancellable *c){
    SoupSession *session=new_session();soup_session_set_timeout(session,4);
    resources_with_session(doc,c,session);
    g_object_unref(session);
}

