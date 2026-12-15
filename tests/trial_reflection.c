/* Private HTTPS only. The test materializes the SAME parser tree twice.
 * The ordinary authorizer acquires the shared source set only once. No
 * response body for the withheld slot is copied to the restricted worker. */
/* A denied network operation is still an attempted side effect. Count
 * broker callbacks separately from the external test server's request log. */
#define trial_classic grant_checked_classic
#define trial_answer grant_checked_answer
#include "trial_known.h"
#undef trial_classic
#undef trial_answer
static unsigned followups;
GBytes *trial_classic(TrialLease *lease,const TrialQuery *q,TrialResult *out,GCancellable *cancel){
    followups++;
    return grant_checked_classic(lease,q,out,cancel);
}
void trial_answer(TrialLease *lease,const TrialQuery *q,TrialResult *out,GCancellable *cancel){
    followups++;
    grant_checked_answer(lease,q,out,cancel);
}
#ifdef G_DISABLE_ASSERT
#error fixture requires its checks
#endif

static int observed(const char *s){
    static const char *const names[]={
        "missing","inert","ran","prefix","owner","sibling","attrs",
        "content","emission","effect","drain","order","requeue","alias"
    };
    for(guint i=0;i<G_N_ELEMENTS(names);i++)if(!g_strcmp0(s,names[i]))return (int)i;
    return -1;
}
static void same_tree(Document *restricted,Document *full){
    g_assert_cmpstr(restricted->url,==,full->url);
    g_assert_cmpuint(restricted->nodes->len,==,full->nodes->len);
    g_assert_true(restricted->origin.document_id!=full->origin.document_id);
    int candidate=0;
    for(guint i=0;i<full->nodes->len;i++){
        const Node *n=g_ptr_array_index(full->nodes,i);
        Node *a=g_ptr_array_index(restricted->nodes,i);
        g_assert_cmpstr(a->name,==,n->name);
        g_assert_cmpuint(a->raw_offset,==,n->raw_offset);
        g_assert_cmpuint(a->raw_length,==,n->raw_length);
        if(!tag(n,"script"))continue;
        g_assert_cmpstr(attr(a,"id"),==,attr(n,"id"));
        g_assert_cmpstr(attr(a,"src"),==,attr(n,"src"));
        g_assert_true(a->parent&&n->parent);
        g_assert_cmpstr(attr(a->parent,"id"),==,attr(n->parent,"id"));
        g_assert_null(a->script);g_assert_null(a->script_url);
        if(!strcmp(attr(a,"id"),"chosen")){candidate++;continue;}
        /* The two common programs must come from the first acquisition.
         * Leave all other blocked slots intact and inert. */
        if(n->script){
            g_assert_true(n->script_url&&origin_allows(&restricted->origin,n->script_url));
            a->script=g_strdup(n->script);
            a->script_url=g_strdup(n->script_url);
        }
    }
    g_assert_cmpint(candidate,==,1);
}
static int execute(Document *d,Response *r,SoupSession *s){
    d->viewport_w=800;d->viewport_h=600;
    start_network(d,r,s);
    TrialLease *lease=g_private_get(&active_grant);
    g_assert_nonnull(lease);g_assert_null(lease->peer);
    lease->allow_script=FALSE;lease->allow_connect=FALSE;
    lease->script_bytes=lease->script_slots=lease->script_hops=0;
    run_fixture_scripts(d,FALSE,NULL);
    stop_network();
    g_assert_cmpuint(followups,==,0);
    g_assert_null(d->session);g_assert_null(d->buffered_clip);
    g_assert_cmpuint(d->synthetic_sources,==,0);
    return observed(d->title);
}
int main(int argc,char **argv){
    (void)acquire; /* This runner specifically tests acquire_for at a fixed 8 KiB. */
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
        int admitted=acquire_for(doc,r,s,cancel,1500*G_TIME_SPAN_MILLISECOND,8192);
        Document *restricted=document_from_response(r,NULL);
        g_assert_nonnull(restricted);
        same_tree(restricted,doc);
        int a=execute(restricted,r,s);
        int b=execute(doc,r,s);
        g_print("case %d %d %d %u %d %d %u %d\n",i,admitted,
            restricted->script_status,(unsigned)restricted->script_errors,a,
            doc->script_status,(unsigned)doc->script_errors,b);
        free_document(restricted);free_document(doc);free_response(r);
    }
    g_object_unref(s);
    return 0;
}
