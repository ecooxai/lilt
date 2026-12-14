/* Full private wire-to-frame test. A fresh test authority and exactly
 * two generated numeric loopback documents; no general interactive URL
 * argument. Not compiled into the application. */
#include "trial_known.h"
static const char *pages[2];
static char *receiving,*loading_css,*viewport_gate;
static gboolean progressive=FALSE,high_definition=FALSE,scaled=FALSE;
static GTlsDatabase *authority;
static Response *open_navigation(PageSource *p,const char *url,GCancellable *cancel,GError **err){
    if(!strcmp(url,"about:blank"))return page_open(p,url,cancel,err);
    if(strcmp(url,pages[0])&&strcmp(url,pages[1])){
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_PERMISSION_DENIED,"Not a private test page");
        return NULL;
    }
    p->session=new_session();
    soup_session_set_proxy_resolver(p->session,NULL);
    soup_session_set_timeout(p->session,2);
    soup_session_set_tls_database(p->session,authority);
    /* Larger cap only for the exact synthetic inventory document. */
    gsize limit=scaled&&!strcmp(url,pages[1])?1536u*1024u:262144;
    Response *r=top_request(p->session,url,url,limit,2*G_TIME_SPAN_SECOND,cancel,err);
    if(r&&(strcmp(r->url,url)||r->status!=200)){
        free_response(r);
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Unexpected test response");
        return NULL;
    }
    p->response=r;
    return r;
}

static void page_scripts(PageSource *p,Document *d,GCancellable *cancel){
    if(!strcmp(d->url,"about:blank")||!p->response||strcmp(d->url,p->response->url))return;
    int scripts=acquire(d,p->response,p->session,cancel);
    if(!scripts||g_cancellable_is_cancelled(cancel))return;
    if(scaled&&!strcmp(d->url,pages[1])){
        g_assert_cmpint(scripts,==,47);
        guint inlines=0,external=0;gsize largest=0,total=0;
        for(guint i=0;i<d->nodes->len;i++){
            const Node *n=g_ptr_array_index(d->nodes,i);
            if(!tag(n,"script")||!n->script)continue;
            if(n->script_url){external++;continue;}
            inlines++;total+=n->raw_length;largest=MAX(largest,n->raw_length);
        }
        g_assert_cmpuint(inlines,==,40);g_assert_cmpuint(external,==,7);
        g_assert_cmpuint(total,==,1421920);g_assert_cmpuint(largest,==,859508);
        g_assert_cmpuint(d->nodes->len,>=,180);g_assert_cmpuint(d->nodes->len,<=,230);
        g_print("Private synthetic page: %u nodes, %u inline, %u external, %"G_GSIZE_FORMAT" inline bytes verified\n",
                d->nodes->len,inlines,external,total);
    }else g_assert_cmpint(scripts,==,(receiving||loading_css||progressive||high_definition||g_str_has_suffix(d->url,"/webm"))?1:2);
    g_assert_null(g_private_get(&active_grant));
    start_network(d,p->response,p->session);
    run_fixture_scripts(d,TRUE,cancel);
    stop_network();
}

#define LILT_TRIAL_GTK 1
#include "mse_gui.c"

int main(int argc,char **argv){
    if((argc!=4&&argc!=5)||!g_path_is_absolute(argv[3]))return 2;
    if(argc==5&&!strcmp(argv[4],"progressive"))progressive=TRUE;
    else if(argc==5&&!strcmp(argv[4],"scale"))scaled=TRUE;
    else if(argc==5&&!strcmp(argv[4],"hd"))high_definition=TRUE;
    else if(argc==5&&!strcmp(argv[4],"viewport")){
        char *folder=g_path_get_dirname(argv[3]);viewport_gate=g_build_filename(folder,"allow-media",NULL);g_free(folder);
    }
    else if(argc==5&&!strcmp(argv[4],"navigation")){
        char *folder=g_path_get_dirname(argv[3]);loading_css=g_build_filename(folder,"loading-css",NULL);g_free(folder);
    }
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
        pages[i]=g_strdup_printf("https://127.0.0.1:%d/%s",port,loading_css?"document":receiving?"actions":high_definition?(i?"next":"lab"):i?"webm":"mp4");
    }
    g_assert_false(same_origin(pages[0],pages[1]));
    GError *error=NULL;
    authority=g_tls_file_database_new(argv[3],&error);
    g_assert_no_error(error);g_assert_nonnull(authority);
    if(loading_css)navigation_preflight();
    lilt_backend=FORCE_CPU;dual=TRUE;
    second=g_strdup(pages[1]);
    g_timeout_add(80,drive,NULL);browser(1,argv,pages[0]);
    g_assert_null(g_private_get(&active_grant));
    g_object_unref(authority);g_free(second);g_free(receiving);g_free(loading_css);g_free(viewport_gate);
    for(int i=0;i<2;i++)g_free((void*)pages[i]);
    return passed?0:1;
}
