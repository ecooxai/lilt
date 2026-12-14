/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int ticks=0;static gboolean passed=FALSE;
static gboolean check_preview(gpointer unused){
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

    if(++ticks>60){gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    GtkNotebook *book=GTK_NOTEBOOK(a->book);
    g_assert_cmpint(gtk_notebook_get_n_pages(book),==,3);
    g_assert_cmpint(gtk_notebook_get_current_page(book),==,0);
    const char *titles[]={"Local field notes","Second stop","Field study"};
    for(int i=0;i<3;i++){
        GtkWidget *panel=gtk_notebook_get_nth_page(book,i);
        Tab *t=g_object_get_data(G_OBJECT(panel),"tab");
        if(!t||t->cancel||!t->doc)return G_SOURCE_CONTINUE;
        g_assert_true(g_str_has_prefix(gtk_label_get_text(GTK_LABEL(t->caption)),titles[i]));
        g_assert_cmpint(t->doc->script_status,==,0);
    }
    passed=TRUE;gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
}
int main(int argc,char **argv){
    const char *urls[]={navigation_url(NULL,"examples/index.html"),navigation_url(NULL,"examples/page-two.html"),navigation_url(NULL,"examples/controls.html")};
    g_timeout_add(100,check_preview,NULL);
    browser_tabs(argc,argv,urls,3,TRUE);
    for(int i=0;i<3;i++)g_free((gpointer)urls[i]);
    if(passed)g_print("three separate tabs verified, first selected, scripts off\n");
    return passed?0:1;
}
