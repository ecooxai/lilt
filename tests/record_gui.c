/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE;
static void shortcut(App *a,guint key,guint mods){
    GdkEventKey ev={.type=GDK_KEY_PRESS,.state=mods,.keyval=key};
    g_assert_true(keys(a->window,&ev,a));
}

static char *files[3];
static guint timer_ticks;
static gboolean drive(gpointer unused){
    (void)unused;
    GList *wins=gtk_window_list_toplevels();App *a=NULL;
    for(GList *it=wins;it;it=it->next){
        GtkWindow *w=it->data;const char *title=gtk_window_get_title(w);
        if(!title||!strstr(title,"Lilt"))continue;
        GtkWidget *v=gtk_bin_get_child(GTK_BIN(w));
        if(!v||!GTK_IS_BOX(v))continue;
        GList *children=gtk_container_get_children(GTK_CONTAINER(v));
        for(GList *k=children;k;k=k->next)if(GTK_IS_NOTEBOOK(k->data)){
            GtkWidget *p=gtk_notebook_get_nth_page(k->data,0);
            if(p){Tab *t=g_object_get_data(G_OBJECT(p),"tab");if(t)a=t->app;}
        }
        g_list_free(children);
    }
    g_list_free(wins);

    if(++ticks>200){g_printerr("Timeout at phase %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);if(!t||!t->cache||!t->doc||t->cancel)return G_SOURCE_CONTINUE;
    timer_ticks++;
    switch(phase){
    case 0:{
        g_assert_cmpstr(t->doc->title,==,"Record fixture");
        g_assert_true(begin_recording(t,files[0],NULL));g_assert_nonnull(a->recording);
        g_assert_true(t->record==a->recording);g_assert_false(begin_recording(t,files[1],NULL));
        g_assert_false(g_file_test(files[0],G_FILE_TEST_EXISTS));
        phase++;timer_ticks=0;break;
    }
    case 1:
        if(timer_ticks<7)break;
        shortcut(a,GDK_KEY_End,0);g_assert_cmpfloat(gtk_adjustment_get_value(t->scroll),>,1300.);
        phase++;timer_ticks=0;break;
    case 2:
        if(timer_ticks<8)break;
        gtk_button_clicked(GTK_BUTTON(a->record_button));phase++;timer_ticks=0;break;
    case 3:{
        if(a->recording)break;
        g_assert_true(g_file_test(files[0],G_FILE_TEST_IS_REGULAR));
        GError *err=NULL;g_assert_false(begin_recording(t,files[0],&err));g_assert_error(err,G_IO_ERROR,G_IO_ERROR_EXISTS);
        g_clear_error(&err);
        g_assert_true(begin_recording(t,files[1],NULL));phase++;timer_ticks=0;break;
    }
    case 4:
        if(timer_ticks<5)break;
        shortcut(a,GDK_KEY_t,GDK_CONTROL_MASK);phase++;timer_ticks=0;break;
    case 5:
        if(a->recording)break;
        g_assert_true(g_file_test(files[1],G_FILE_TEST_IS_REGULAR));
        g_assert_true(begin_recording(t,files[2],NULL));phase++;timer_ticks=0;break;
    case 6:
        if(timer_ticks<4)break;
        passed=TRUE;gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,3);
    char *url=navigation_url(NULL,argv[1]);g_assert_nonnull(url);
    files[0]=g_build_filename(argv[2],"page.webm",NULL);
    files[1]=g_build_filename(argv[2],"switch.webm",NULL);
    files[2]=g_build_filename(argv[2],"close.webm",NULL);
    lilt_backend=FORCE_CPU;
    g_timeout_add(100,drive,NULL);browser(1,argv,url);g_free(url);
    for(int i=0;i<3;i++){g_assert_true(g_file_test(files[i],G_FILE_TEST_IS_REGULAR));g_free(files[i]);}
    g_print("Record, scroll, stop, reject overwrite, auto-stop on switch and wait at close: %s\n",passed?"PASS":"FAIL");
    return passed?0:1;
}
