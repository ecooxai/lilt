/* Full private wire-to-frame test. A fresh test authority and exactly
 * two generated numeric loopback documents; no general interactive URL
 * argument. Not compiled into the application. */
#include "trial_known.h"
static const char *pages[2];
static char *receiving;
static gboolean progressive=FALSE,high_definition=FALSE;
static GTlsDatabase *authority;
typedef struct { SoupSession *session;const Response *response; } Pending;
static void pending_free(gpointer data){
    Pending *p=data;
    g_object_unref(p->session);g_free(p);
}
static GPrivate active=G_PRIVATE_INIT(pending_free);

static Response *trial_open(const char *url,GCancellable *cancel,GError **error){
    if(!strcmp(url,"about:blank"))return fetch(url,cancel,error);
    g_assert_null(g_private_get(&active));
    g_assert_true(!strcmp(url,pages[0])||!strcmp(url,pages[1]));
    SoupSession *session=new_session();
    soup_session_set_proxy_resolver(session,NULL);
    soup_session_set_timeout(session,2);
    soup_session_set_tls_database(session,authority);
    Response *r=request(url,url,262144,session,cancel,error);
    g_assert_nonnull(r);g_assert_cmpstr(r->url,==,url);g_assert_cmpint(r->status,==,200);
    Pending *p=g_new0(Pending,1);p->session=session;p->response=r;
    g_private_set(&active,p);return r;
}

static void trial_run(Document *d,GCancellable *cancel){
    if(!strcmp(d->url,"about:blank"))return;
    Pending *p=g_private_get(&active);g_assert_nonnull(p);
    g_assert_cmpstr(d->url,==,p->response->url);
    int scripts=acquire(d,p->response,p->session,cancel);
    if(g_cancellable_is_cancelled(cancel)){g_private_replace(&active,NULL);return;}
    g_assert_cmpint(scripts,==,(receiving||progressive||high_definition||g_str_has_suffix(d->url,"/webm"))?1:2);
    g_assert_null(g_private_get(&active_grant));
    start_network(d,p->response,p->session);
    run_fixture_scripts(d,TRUE,cancel);
    stop_network();
    g_private_replace(&active,NULL);
}

#define LILT_TRIAL_GTK 1
#define fetch trial_open
#define run_gui_scripts trial_run
#include "mse_gui.c"
#undef fetch
#undef run_gui_scripts

int main(int argc,char **argv){
    if((argc!=4&&argc!=5)||!g_path_is_absolute(argv[3]))return 2;
    if(argc==5&&!strcmp(argv[4],"progressive"))progressive=TRUE;
    else if(argc==5&&!strcmp(argv[4],"hd"))high_definition=TRUE;
    else if(argc==5){
        if(strcmp(argv[4],"events"))return 2;
        char *folder=g_path_get_dirname(argv[3]);receiving=g_build_filename(folder,"receiving",NULL);g_free(folder);
    }
    g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":0");
    for(int i=0;i<2;i++){
        const char *v=argv[i+1];
        if(!*v||strlen(v)>5||strspn(v,"0123456789")!=strlen(v))return 2;
        int port=atoi(v);if(port<1024||port>65535)return 2;
        pages[i]=g_strdup_printf("https://127.0.0.1:%d/%s",port,receiving?"actions":high_definition?(i?"next":"lab"):i?"webm":"mp4");
    }
    g_assert_false(same_origin(pages[0],pages[1]));
    GError *error=NULL;
    authority=g_tls_file_database_new(argv[3],&error);
    g_assert_no_error(error);g_assert_nonnull(authority);
    lilt_backend=FORCE_CPU;dual=TRUE;
    second=g_strdup(pages[1]);
    g_timeout_add(80,drive,NULL);browser(1,argv,pages[0]);
    g_assert_null(g_private_get(&active_grant));
    g_object_unref(authority);g_free(second);g_free(receiving);
    for(int i=0;i<2;i++)g_free((void*)pages[i]);
    return passed?0:1;
}
