/* Observe the ordinary C document loader on private, fixed HTTPS pages.
 * No script runner, acquisition grants, or VM activation. */
#include "src/net.c"
#include "src/document_loader.h"
#include "src/typed_policy.h"
#if !defined(LILT_TT_PARSE_ONLY) || defined(LILT_TYPED_FIXTURE)
#error No interpreter in the ordinary header test
#endif
#ifdef G_DISABLE_ASSERT
#error This fixture requires enabled checks
#endif

static void observe(unsigned i,Response *r,const char *origin){
    g_assert_nonnull(r);g_assert_cmpint(r->status,==,200);
    g_assert_true(same_origin(origin,r->url));g_assert_cmpstr(r->mime,==,"text/html");
    guint count=r->csp_count,dropped=r->csp_dropped;
    g_auto(GStrv) fields=response_policy_fields(r);
    g_autofree char *joined=r->csp?g_compute_checksum_for_string(G_CHECKSUM_SHA256,r->csp,-1):g_strdup("-");
    if(count){
        g_assert_nonnull(fields);g_assert_false(dropped);
        g_assert_cmpuint(g_strv_length(fields),==,count);
        g_autofree char *text=g_strjoinv(", ",fields);
        g_assert_cmpstr(text,==,r->csp);
        guint16 end=r->csp_ends[count-1];
        r->csp_ends[count-1]=end?(guint16)(end-1):1;
        g_assert_null(response_policy_fields(r));
        r->csp_ends[count-1]=end;
    }else g_assert_null(fields);
    g_autoptr(GError) err=NULL;
    Document *d=document_load(r,NULL,&err);
    g_assert_no_error(err);g_assert_nonnull(d);
    /* The returned field vector must outlive both transport and Response. */
    free_response(r);
    g_assert_cmpstr(d->title,==,"Initial");g_assert_false(d->truncated);
    g_assert_true(origin_allows(&d->origin,origin));g_assert_null(d->session);
    unsigned scripts=0,inline_ok=0;
    TTProfile profile={0};
    unsigned recognized=0;
    for(unsigned j=0;j<d->nodes->len;j++){
        Node *n=g_ptr_array_index(d->nodes,j);
        g_assert_null(n->script);g_assert_null(n->script_url);
        if(tag(n,"script")){
            scripts++;g_assert_cmpstr(attr(n,"nonce"),==,"Qmx1ZQ==");
            inline_ok=!!policy_inline(d,CSP_SCRIPT_ELEM,n,"document.title='not run';");
            /* Inspect only. The parser's refusal is terminal: no fallback
             * to a partial list, to an invented nonce or to response text. */
            if(!dropped&&fields&&!d->policy_incomplete)
                recognized=!!tt_compile(&profile,(const char *const *)fields,count,attr(n,"nonce"));
        }
    }
    g_assert_cmpuint(scripts,==,1);
    g_assert_cmpuint(recognized,==,profile.active);
    if(recognized)g_assert_true(inline_ok);
    else g_assert_false(profile.layers||profile.required||profile.lists||profile.names);
    guint image_ok=!!policy_url(d,CSP_IMAGE,origin);
    g_autoptr(GChecksum) sum=g_checksum_new(G_CHECKSUM_SHA256);
    for(unsigned n=0;n<count;n++)g_checksum_update(sum,(const guchar *)fields[n],strlen(fields[n])+1);
    g_print("%u %u %u %u %u %s %s %u %u %u %u %u\n",i,count,dropped,inline_ok,image_ok,
            g_checksum_get_string(sum),joined,profile.layers,profile.required,profile.lists,
            tt_admit(&profile,"note",0),tt_admit(&profile,"note",1));
    free_document(d);
}
int main(int argc,char **argv){
    if(argc!=4||!*argv[1]||strlen(argv[1])>5||strspn(argv[1],"0123456789")!=strlen(argv[1])||
       !*argv[2]||strlen(argv[2])>2||strspn(argv[2],"0123456789")!=strlen(argv[2]))return 2;
    int port=atoi(argv[1]),count=atoi(argv[2]);
    if(port<1024||port>65535||count<1||count>48)return 2;
    Response joined_only={.csp="script-src 'self'"};
    g_assert_null(response_policy_fields(&joined_only));
    ua_begin();
    g_autofree char *base=g_strdup_printf("https://127.0.0.1:%d/",port);
    g_autoptr(SoupSession) s=new_session();
    soup_session_set_timeout(s,2);soup_session_set_proxy_resolver(s,NULL);
    GError *err=NULL;
    Response *untrusted=request(base,base,512,s,NULL,&err);
    g_assert_null(untrusted);g_assert_error(err,G_TLS_ERROR,G_TLS_ERROR_BAD_CERTIFICATE);
    g_clear_error(&err);
    g_autoptr(GTlsDatabase) db=g_tls_file_database_new(argv[3],&err);
    g_assert_no_error(err);g_assert_nonnull(db);
    soup_session_set_tls_database(s,db);
    for(int i=0;i<count;i++){
        g_autofree char *url=g_strdup_printf("%sfields/%d",base,i);
        g_autoptr(GCancellable) c=g_cancellable_new();
        Response *r=top_request(s,url,base,8192,2*G_TIME_SPAN_SECOND,c,&err);
        g_assert_no_error(err);observe((unsigned)i,r,base);
    }
    ua_end();return 0;
}
