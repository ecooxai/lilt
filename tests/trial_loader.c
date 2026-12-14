/* Test-only two-origin classic loader. No production user flag. The only
 * command-line value is an ephemeral port of our numeric-loopback fixture.
 * Program and document path set are fixed by the runner, not external URLs. */
#include "src/net.c"
#include "src/classic_policy.h"
#include "trial_fetch.h"
#include <stdio.h>

void run_fixture_scripts(Document *d);
static int acquire(Document *d,const Response *r,SoupSession *session){
    if(!classic_document(d,r))return 0;
    size_t budget=131072;
    guint requested=0,accepted=0;
    for(guint i=0;i<d->nodes->len&&requested<24&&budget;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!tag(n,"script")||n->script||!*attr(n,"src")||field_has(n,"async")||
           field_has(n,"crossorigin")||field_has(n,"nomodule")||field_has(n,"nonce"))continue;
        if(*attr(n,"type")&&!classic_mime(attr(n,"type")))continue;
        char *url=resolve_url(d->url,attr(n,"src"));
        if(!url||!origin_allows(&d->origin,url)){g_free(url);continue;}
        requested++;
        Response *js=request(url,d->url,budget,session,NULL,NULL);
        if(js){
            gsize bytes=g_bytes_get_size(js->body);
            if(classic_source(d,n,js,budget)){
                accepted++;budget-=bytes+1;
            }else budget=bytes>=budget?0:budget-bytes;
            free_response(js);
        }
        g_free(url);
    }
    return (int)accepted;
}

typedef struct {const char *path,*title; int scripts;} Expect;
static const Expect checks[]={
    {"valid","accepted",1},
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
    {"meta-restricted","initial",0},
    {"unsupported-base","initial",0},
    {"signed","accepted",1},
    {"invalid-hash","initial",0},
    {"multiple-hashes","accepted",1},
    {"strongest","initial",0},
    {"inline","initial",0},
    {"nonclassic","initial",0},
    {"denied-media","NotAllowedError",1},
    {"fresh-a","sets global",1},
    {"fresh-b","undefined",1},
    {"same","correct origin",1},
    {"wrong-document","initial",0},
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
#ifdef LILT_MEDIA_ISOLATED
    {"read-media-mp4","ended:mp4",1},
    {"read-media-webm","ended:webm",1},
    {"read-dual-mp4","paired:mp4",1},
    {"read-dual-webm","paired:webm",1},
#endif
};
int main(int argc,char **argv){
    if((argc!=2&&argc!=3)||!*argv[1]||strlen(argv[1])>5||strspn(argv[1],"0123456789")!=strlen(argv[1]))return 2;
    guint port=(guint)atoi(argv[1]);if(port<1024||port>65535)return 2;
    char *base=g_strdup_printf("%s://127.0.0.1:%u/",argc==3?"https":"http",port);
    ua_begin();
    SoupSession *session=new_session();
    soup_session_set_timeout(session,2);soup_session_set_proxy_resolver(session,NULL);
    if(argc==3){
        /* Per-session test CA only. Verify the normal trust store rejects
         * the temporary fixture before adding its private test authority. */
        GError *error=NULL;
        Response *probe=request(base,base,4096,session,NULL,&error);
        g_assert_null(probe);g_assert_error(error,G_TLS_ERROR,G_TLS_ERROR_BAD_CERTIFICATE);g_clear_error(&error);
        GTlsDatabase *db=g_tls_file_database_new(argv[2],&error);
        g_assert_no_error(error);g_assert_nonnull(db);
        soup_session_set_tls_database(session,db);g_object_unref(db);
    }
    guint64 last_id=0;
    for(guint i=0;i<G_N_ELEMENTS(checks);i++){
        const Expect *t=&checks[i];
        char *url=g_strconcat(base,t->path,NULL);
        Response *r=request(url,base,262144,session,NULL,NULL);
        g_assert_nonnull(r);g_assert_true(same_origin(base,r->url));
        Document *d=document_from_response(r,NULL);
        g_assert_nonnull(d);g_assert_true(origin_allows(&d->origin,base));
        g_assert_cmpuint(d->origin.document_id,>,last_id);last_id=d->origin.document_id;
        g_print("trial %s: ",t->path);fflush(stdout);
        int count=acquire(d,r,session);g_assert_cmpint(count,==,t->scripts);
        d->viewport_w=800;d->viewport_h=600;
        start_network(d,r,session);
        run_fixture_scripts(d);
        stop_network();
        g_assert_cmpint(d->script_status,==,count);
        g_assert_cmpstr(d->title,==,t->title);g_assert_null(d->session);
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
