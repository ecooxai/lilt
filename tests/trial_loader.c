/* Isolated fixture only, never a production flag. Host and peer are numeric
 * loopback ports on the same scheme; the optional test CA applies to this
 * one session only. Document and program paths are fixed by the runner. */
#include "trial_known.h"
#include "policy_cases.h"

typedef struct {const char *path,*title; int scripts;} Expect;
static const Expect checks[]={
    {"valid","accepted",1},
    {"read-aggregate","initial",1},
    {"budget-dynamic","retained debit",1},
    {"budget-balance","released",1},
    {"chunk-test-ordered","A1B2",1},
    {"chunk-test-hash","A1",1},
    {"chunk-test-mismatch","!",1},
    {"chunk-test-mime","!",1},
    {"chunk-test-status","!",1},
    {"chunk-test-policy","!",1},
    {"chunk-test-meta","!",1},
    {"chunk-test-origin","!",1},
    {"chunk-test-redirect","!",1},
    {"chunk-test-big","L1",1},
    {"chunk-test-quota","A1A2A3A4!",1},
    {"chunk-test-nested","N1B2",1},
    {"chunk-test-after","A1",1},
    {"chunk-test-detached","skipped",1},
    {"chunk-test-mutation","F1",1},
    {"chunk-test-immutable","!",1},
    {"chunk-test-removed","F1",1},
    {"chunk-test-attached","F99",1},
    {"chunk-test-subtree","F99O99",1},
    {"chunk-test-clone","F1",1},
    {"chunk-test-chain","C1JO2",1},
    {"chunk-test-queue","JF1",1},
    {"large-app",NULL,47},
    {"large-search",NULL,39},
    {"large-count","initial",0},
    {"inline-nonce","inline ready",1},
    {"inline-hash","inline ready",1},
    {"inline-wrong","initial",0},
    {"inline-mismatch","initial",0},
    {"inline-override","initial",0},
    {"inline-unchecked","initial",0},
    {"inline-meta","initial",0},
    {"inline-sequence","inline ready + external",2},
    {"inline-compiler","EvalError",1},
    {"classics","first:second:last",3},
    {"external","initial",0},
    {"redirect","accepted",1},
    {"outside","initial",0},
    {"mislabelled","initial",0},
    {"not-found","initial",0},
    {"missing-header","initial",0},
    {"no-script","initial",0},
    {"no-elements","initial",0},
    {"unknown-policy","initial",0},
    {"cut-policy","initial",0},
    {"incomplete-tag","initial",0},
    {"unclosed-comment","initial",0},
    {"truncated-node","initial",0},
    {"invalid-text","initial",0},
    {"source-exact","initial:second",2},
    {"string-policy","six string compilers denied",1},
    {"string-module","six string compilers denied",1},
    {"budget-length","initial",0},
    {"budget-status","initial",0},
    {"budget-redirect","initial",0},
    {"budget-hops","initial",0},
    {"budget-stopped","initial",0},
    {"budget-deadline","initial",0},
    {"budget-parent","initial",0},
    {"meta-restricted","initial",0},
    {"unsupported-base","initial",0},
    {"signed","accepted",1},
    {"invalid-hash","initial",0},
    {"multiple-hashes","accepted",1},
    {"strongest","initial",0},
    {"inline","initial",0},
    {"nonclassic","initial",0},
    {"module","interactive:42:true",1},
    {"module-policy","initial",0},
    {"module-outside","initial",0},
    {"module-rejected","TypeError",1},
    {"module-sri","initial",0},
    {"module-async","first:last",2},
    {"denied-media","NotAllowedError",1},
    {"permission-default","111:000:denied",1},
    {"permission-split","010:000:denied",1},
    {"permission-public","101:100:denied",1},
    {"permission-empty","000:000:denied",1},
    {"permission-conservative","000:000:denied",1},
    {"permission-repeat","011:000:denied",1},
    {"fresh-a","sets global",1},
    {"fresh-b","undefined",1},
    {"same","correct origin",1},
    {"wrong-document","initial",0},
    {"read-xhr-events","1234:hello:200:text/plain",1},
    {"read-xhr-json","ok:7",1},
    {"read-xhr-bytes","0,255,128,16",1},
    {"read-xhr-blob","application/octet-stream:4",1},
    {"read-xhr-redirect","true:hello",1},
    {"read-xhr-missing","404:not here",1},
    {"read-xhr-abort","abort:end:0",1},
    {"read-xhr-replace","200:hello",1},
    {"read-xhr-refuse","denied:3",1},
    {"read-xhr-policy","denied:0",1},
    {"read-xhr-cancel-headers","12A4",1},
    {"read-xhr-timeout","timed-out:0",1},
    {"read-xhr-chained","hello 7",1},
    {"read-json","ok:7:TypeError",1},
    {"read-chain","good:hello:hello",1},
    {"read-spelling","wire:/echo/%41%2e%7a?q=%41%2b%25",1},
    {"read-cross","TypeError",1},
    {"read-outside","TypeError",1},
    {"read-policy","TypeError",1},
    {"read-size","TypeError",1},
    {"read-post","TypeError",1},
    {"read-missing","false:404:not here",1},
    {"read-syntax","SyntaxError",1},
    {"read-batch","8 reads, 1 refusal",1},
    {"read-credential","TypeError",1},
    {"read-bytes","0:255:128:16",1},
    {"read-stream","hello:hello:true",1},
    {"read-request","GET:hello:hello",1},
    {"read-cancel","true:AbortError:hello",1},
    {"read-deferred","true:hello",1},
    {"read-headers","TypeError",1},
    {"read-window","full range",1},
    {"read-window-end","final byte",1},
    {"read-window-seq","stable windows",1},
    {"read-window-no","TypeError",1},
    {"read-window-short","TypeError",1},
    {"read-window-peer","TypeError",1},
    {"read-window-abort","AbortError",1},
    {"read-window-options","4 unsupported options",1},
    {"read-cookies","TypeError",1},
    {"read-options","TypeError",1},
    {"read-body","basic:application/octet-stream:4",1},
    {"cors-exact","cors:200:true:text/plain:public:null",1},
    {"cors-star","cors:200:true:text/plain:public:null",1},
    {"cors-omit","cors:200:true:text/plain:public:null",1},
    {"cors-not-found","cors:404:false:text/plain:missing:null",1},
    {"cors-follow","cors:200:true:text/plain:reached:null:true",1},
    {"cors-absent","TypeError",1},
    {"cors-mismatch","TypeError",1},
    {"cors-opaque","TypeError",1},
    {"cors-duplicate","TypeError",1},
    {"cors-list","TypeError",1},
    {"cors-redirect-deny","TypeError",1},
    {"cors-redirect-leave","TypeError",1},
    {"cors-same-only","TypeError",1},
    {"cors-credentials","TypeError",1},
    {"cors-custom","TypeError",1},
    {"cors-post","TypeError",1},
    {"cors-nocors","TypeError",1},
    {"cors-policy","TypeError",1},
    {"cors-meta","TypeError",1},
    {"cors-scheme","TypeError",1},
    {"cors-self","TypeError",1},
#ifdef LILT_MEDIA_ISOLATED
    {"read-media-mp4","ended:mp4",1},
    {"read-media-webm","ended:webm",1},
    {"read-dual-mp4","paired:mp4",1},
    {"read-dual-webm","paired:webm",1},
#endif
};
static gpointer cancel_batch(gpointer data){
    g_usleep(180000);
    g_cancellable_cancel(data);
    return NULL;
}
static void check_ledger(void){
    ResourceBudget b;budget_start(&b,NULL,G_TIME_SPAN_SECOND,9,2);
    GInputStream *s=g_memory_input_stream_new_from_data("abcde",5,NULL);
    GBytes *good=read_bounded(s,6,b.cancel,NULL,&b);
    g_assert_nonnull(good);g_assert_cmpuint(b.left,==,4);
    g_bytes_unref(good);g_object_unref(s);
    s=g_memory_input_stream_new_from_data("abcde",5,NULL);
    g_assert_null(read_bounded(s,6,b.cancel,NULL,&b));
    g_assert_cmpuint(b.left,==,0);g_assert_false(budget_open(&b));
    g_object_unref(s);g_assert_true(budget_finish(&b));
    budget_start(&b,NULL,G_TIME_SPAN_SECOND,5,2);
    s=g_memory_input_stream_new_from_data("abcde",5,NULL);
    good=read_bounded(s,5,b.cancel,NULL,&b);
    g_assert_nonnull(good);g_assert_cmpuint(b.left,==,0);
    g_bytes_unref(good);g_object_unref(s);g_assert_true(budget_finish(&b));
}
int main(int argc,char **argv){
    check_ledger();
    if(argc!=3&&argc!=4)return 2;
    for(int i=1;i<=2;i++){
        if(!*argv[i]||strlen(argv[i])>5||strspn(argv[i],"0123456789")!=strlen(argv[i]))return 2;
        guint port=(guint)atoi(argv[i]);if(port<1024||port>65535)return 2;
    }
    if(atoi(argv[1])==atoi(argv[2]))return 2;
    const char *scheme=argc==4?"https":"http";
    char *base=g_strdup_printf("%s://127.0.0.1:%d/",scheme,atoi(argv[1]));
    g_autofree char *peer=g_strdup_printf("%s://127.0.0.1:%d",scheme,atoi(argv[2]));
    ua_begin();
    SoupSession *session=new_session();
    soup_session_set_timeout(session,2);soup_session_set_proxy_resolver(session,NULL);
    if(argc==4){
        /* Per-session test CA only. Verify the normal trust store rejects
         * the temporary fixture before adding its private test authority. */
        GError *error=NULL;
        Response *probe=request(base,base,4096,session,NULL,&error);
        g_assert_null(probe);g_assert_error(error,G_TLS_ERROR,G_TLS_ERROR_BAD_CERTIFICATE);g_clear_error(&error);
        GTlsDatabase *db=g_tls_file_database_new(argv[3],&error);
        g_assert_no_error(error);g_assert_nonnull(db);
        soup_session_set_tls_database(session,db);g_object_unref(db);
    }
    check_resources(base,session);
    guint64 last_id=0;
    for(guint i=0;i<G_N_ELEMENTS(checks);i++){
        const Expect *t=&checks[i];
        char *url=g_strconcat(base,t->path,NULL);
        Response *r=request(url,base,LILT_MAX_BODY,session,NULL,NULL);
        g_assert_nonnull(r);g_assert_true(same_origin(base,r->url));
        Document *d=document_from_response(r,NULL);
        g_assert_nonnull(d);g_assert_true(origin_allows(&d->origin,base));
        g_assert_cmpuint(d->origin.document_id,>,last_id);last_id=d->origin.document_id;
        g_print("trial %s: ",t->path);fflush(stdout);
        g_autoptr(GCancellable) parent=g_cancellable_new();
        gboolean expiry=!strcmp(t->path,"budget-deadline");
        gboolean manual=!strcmp(t->path,"budget-parent");
        gboolean stopped=!strcmp(t->path,"budget-stopped");
        if(stopped)g_cancellable_cancel(parent);
        GThread *stop=manual?g_thread_new("test-stop",cancel_batch,parent):NULL;
        gint64 begin=g_get_monotonic_time();
        int count=g_str_has_prefix(t->path,"budget-")?
            acquire_for(d,r,session,parent,expiry?260000:1500000,131072):acquire(d,r,session,parent);
        gint64 spent=g_get_monotonic_time()-begin;
        if(stop)g_thread_join(stop);
        g_assert_cmpint(g_cancellable_is_cancelled(parent),==,manual||stopped);
        if(manual||expiry){
            g_assert_cmpint(spent,>=,manual?120000:210000);
            g_assert_cmpint(spent,<,750000);
            for(guint j=0;j<d->nodes->len;j++){
                Node *item=g_ptr_array_index(d->nodes,j);
                g_assert_null(item->script);g_assert_null(item->script_url);
            }
            g_print("canceled in %"G_GINT64_FORMAT" ms ",spent/1000);
        }
        g_assert_cmpint(count,==,t->scripts);
        d->viewport_w=800;d->viewport_h=600;
        start_peer(d,r,session,peer);
        begin=g_get_monotonic_time();
        run_fixture_scripts(d,FALSE,NULL);
        spent=g_get_monotonic_time()-begin;
        stop_network();
        if(!strcmp(t->path,"read-aggregate")){
            /* Each request separately fits the per-response timeout. Without
             * one independent turn clock this would finish in over 3.3s. */
            g_assert_cmpint(spent,>=,2200000);g_assert_cmpint(spent,<,3250000);
            g_assert_cmpint(d->script_status,==,-1);
            g_print("turn canceled in %"G_GINT64_FORMAT" ms ",spent/1000);
        }else g_assert_cmpint(d->script_status,==,count);
        if(t->title)g_assert_cmpstr(d->title,==,t->title);
        else{
            g_assert_cmpuint(d->script_errors,==,0);
            g_print("%s ",d->title);
        }
        g_assert_null(d->session);
        if(!strcmp(t->path,"source-exact"))g_assert_cmpuint(d->script_errors,==,1);
        if(!strcmp(t->path,"truncated-node"))g_assert_true(d->truncated);
        g_assert_cmpuint(d->synthetic_sources,==,0);
        if(g_str_has_prefix(t->path,"read-dual-")){
            g_assert_nonnull(d->buffered_video);g_assert_true(tag(d->buffered_video,"video"));
            g_assert_nonnull(d->buffered_clip);g_assert_nonnull(d->buffered_audio);
            g_assert_cmpstr(d->buffered_type,==,!strcmp(t->path,"read-dual-mp4")?"video/mp4":"video/webm");
            char *vs=g_compute_checksum_for_bytes(G_CHECKSUM_SHA256,d->buffered_clip);
            char *as=g_compute_checksum_for_bytes(G_CHECKSUM_SHA256,d->buffered_audio);
            g_print("video=%s audio=%s ",vs,as);g_free(vs);g_free(as);
        }else if(g_str_has_prefix(t->path,"read-media-")){
            g_assert_null(d->buffered_audio);
            g_assert_nonnull(d->buffered_clip);g_assert_nonnull(d->buffered_video);
            g_assert_true(tag(d->buffered_video,"video"));
            g_assert_cmpstr(d->buffered_type,==,!strcmp(t->path,"read-media-mp4")?"video/mp4":"video/webm");
            char *sha=g_compute_checksum_for_bytes(G_CHECKSUM_SHA256,d->buffered_clip);
            g_print("sha256=%s ",sha);g_free(sha);
        }else g_assert_null(d->buffered_clip);
        g_print("ok\n");
        free_document(d);free_response(r);g_free(url);
    }
    g_object_unref(session);ua_end();g_free(base);
    return 0;
}
