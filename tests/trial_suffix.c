/* Loopback HTTPS diagnostics. No page argument, production switch or added
 * browser permission. Every request has a validated same-origin owner.
 * A second test server observes attempted cross-origin redirects. */
#include "trial_known.h"
#ifdef G_DISABLE_ASSERT
#error trial fixture requires its checks
#endif

/* Marker is set only by an actual test script. No script source, response
 * data, error text or document title is sent to the supervising harness. */
static int observed(const char *s){
    if(!g_strcmp0(s,"untouched"))return 0;
    if(!g_strcmp0(s,"provider"))return 1;
    if(!g_strcmp0(s,"ready"))return 2;
    return -1;
}
int main(int argc,char **argv){
    (void)acquire; /* This runner specifically tests acquire_for at a fixed 4 KiB. */
    if(argc!=4||!*argv[1]||strlen(argv[1])>5||strspn(argv[1],"0123456789")!=strlen(argv[1])||
       !*argv[2]||strlen(argv[2])>2||strspn(argv[2],"0123456789")!=strlen(argv[2]))return 2;
    int port=atoi(argv[1]),count=atoi(argv[2]);
    if(port<1024||port>65535||count<1||count>48)return 2;
    g_autofree char *base=g_strdup_printf("https://127.0.0.1:%d/",port);
    ua_begin();
    SoupSession *s=new_session();
    soup_session_set_timeout(s,2);soup_session_set_proxy_resolver(s,NULL);
    GError *err=NULL;
    Response *no=request(base,base,512,s,NULL,&err);
    g_assert_null(no);g_assert_error(err,G_TLS_ERROR,G_TLS_ERROR_BAD_CERTIFICATE);g_clear_error(&err);
    GTlsDatabase *db=g_tls_file_database_new(argv[3],&err);
    g_assert_no_error(err);g_assert_nonnull(db);
    soup_session_set_tls_database(s,db);g_object_unref(db);
    for(int i=0;i<count;i++){
        g_autofree char *url=g_strdup_printf("%spage/%d",base,i);
        Response *r=request(url,base,8192,s,NULL,&err);
        g_assert_no_error(err);g_assert_nonnull(r);
        g_assert_cmpstr(r->url,==,url);g_assert_cmpint(r->status,==,200);
        Document *doc=document_from_response(r,NULL);
        g_assert_nonnull(doc);g_assert_true(origin_allows(&doc->origin,base));
        g_assert_cmpstr(doc->title,==,"untouched");
        g_autoptr(GCancellable) cancel=g_cancellable_new();
        int admitted=acquire_for(doc,r,s,cancel,1500*G_TIME_SPAN_MILLISECOND,4096);
        int copies=0;
        for(guint j=0;j<doc->nodes->len;j++){
            const Node *n=g_ptr_array_index(doc->nodes,j);
            if(!n->script){g_assert_null(n->script_url);continue;}
            g_assert_true(tag(n,"script")&&field_has(n,"src")&&!template_content(n));
            g_assert_true(n->script_url&&origin_allows(&doc->origin,n->script_url));copies++;
        }
        g_assert_cmpint(copies,==,admitted);
        doc->viewport_w=800;doc->viewport_h=600;
        start_network(doc,r,s);
        run_fixture_scripts(doc,FALSE,NULL);
        stop_network();
        g_assert_cmpint(doc->script_status,==,admitted);
        g_assert_null(doc->session);g_assert_null(doc->buffered_clip);
        g_assert_cmpuint(doc->synthetic_sources,==,0);
        int marker=observed(doc->title);
        g_assert_cmpint(marker,>=,0);
        g_print("case %d %d %u %d\n",i,admitted,(unsigned)doc->script_errors,marker);
        free_document(doc);free_response(r);
    }
    g_object_unref(s);
    return 0;
}
