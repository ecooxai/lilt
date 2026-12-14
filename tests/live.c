/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE;
static void shortcut(App *a,guint key,guint mods){
    GdkEventKey ev={.type=GDK_KEY_PRESS,.state=mods,.keyval=key};
    g_assert_true(keys(a->window,&ev,a));
}
static void choose(Tab *t,int id){
    g_assert_cmpint(id,<,(int)t->doc->controls->len);
    Node *n=g_ptr_array_index(t->doc->controls,id);
    GdkEventButton e={.type=GDK_BUTTON_PRESS,.button=1,.x=(n->x+2)*t->zoom,.y=(n->y+2-gtk_adjustment_get_value(t->scroll))*t->zoom};
    g_assert_true(click(t->view,&e,t));
}
static char *guide,*stress;
static Node *by_id(Document *d,const char *id){
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!strcmp(attr(n,"id"),id))return n;
    }
    return NULL;
}
static void expect(Document *d,const char *id,const char *text){
    Node *n=by_id(d,id);g_assert_nonnull(n);g_assert_nonnull(n->first);
    g_assert_cmpstr(n->first->text,==,text);
}
static void capture(App *a,const char *file){
    if(!g_getenv("LILT_TEST_VISUALS"))return;
    GdkWindow *window=gtk_widget_get_window(a->window);g_assert_nonnull(window);
    gpointer owner=NULL;gdk_window_get_user_data(window,&owner);g_assert_true(owner==a->window);
    g_assert_true(gtk_widget_get_mapped(a->window));
    /* This function is only used on a separate private test Xvfb. */
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    GdkPixbuf *p=gdk_pixbuf_get_from_window(window,0,0,gdk_window_get_width(window),gdk_window_get_height(window));
    g_assert_nonnull(p);g_assert_true(gdk_pixbuf_save(p,file,"png",NULL,NULL));g_object_unref(p);
}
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

    if(++ticks>180){g_printerr("Timeout: %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);if(!t||t->cancel||!t->cache||!t->doc||t->script_io)return G_SOURCE_CONTINUE;
    Document *d=t->doc;
    g_print("event state %d: %s\n",phase,d->title);
    switch(phase++){
    case 0:
        g_assert_cmpint(d->script_status,==,1);g_assert_nonnull(d->session);
        g_assert_cmpstr(d->title,==,"Tidal pools | Field Atlas");g_assert_cmpuint(d->controls->len,==,3);
        expect(d,"count","Your field notes");capture(a,"tmp/live-01.png");choose(t,1);break;
    case 1:
        expect(d,"count","Your field notes  ·  1");expect(d,"stops","Tidal pools");
        choose(t,0);break;
    case 2:
        g_assert_cmpstr(d->title,==,"Redwood groves | Field Atlas");
        g_assert_cmpstr(attr(by_id(d,"panel"),"class"),==,"redwood");
        g_assert_nonnull(strstr(gtk_window_get_title(GTK_WINDOW(a->window)),"Redwood groves"));
        capture(a,"tmp/live-02.png");choose(t,1);choose(t,0);
        g_assert_cmpuint(t->action_count,==,1);break;
    case 3:
        g_assert_cmpstr(d->title,==,"High desert | Field Atlas");
        expect(d,"stops","Tidal pools   →   Redwood groves");
        capture(a,"tmp/live-03.png");
        shortcut(a,GDK_KEY_Tab,0);shortcut(a,GDK_KEY_space,0);break;
    case 4:
        expect(d,"count","Your field notes  ·  3");
        expect(d,"stops","Tidal pools   →   Redwood groves   →   High desert");
        shortcut(a,GDK_KEY_Return,0);break;
    case 5:
        expect(d,"count","Your field notes  ·  2");
        choose(t,2);break;
    case 6:
        expect(d,"count","Your field notes");g_assert_cmpstr(d->title,==,"Tidal pools | Field Atlas");
        choose(t,0);navigate(t,stress,TRUE);break;
    case 7:
        g_assert_nonnull(d->session);g_assert_cmpstr(d->title,==,"Small counter");
        for(int i=0;i<12;i++)choose(t,0);
        break;
    case 8:
        g_assert_cmpstr(d->title,==,"Count 12");
        expect(d,"label","12");g_assert_cmpstr(attr(by_id(d,"label"),"data-value"),==,"12");
        choose(t,1);break;
    case 9:
        g_assert_null(d->session);g_assert_cmpstr(d->title,==,"Count 12");
        g_assert_true(field_disabled(by_id(d,"hang")));
        enable_local_scripts=FALSE;
        navigate(t,guide,TRUE);break;
    case 10:
        g_assert_null(d->session);g_assert_cmpint(d->script_status,==,0);
        g_assert_cmpstr(d->title,==,"Field Atlas");g_assert_true(field_disabled(by_id(d,"nextPlace")));
        passed=TRUE;gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,1);
    guide=navigation_url(NULL,"examples/field-guide.html");stress=navigation_url(NULL,"tests/live-fixture.html");
    g_assert_true(g_str_has_prefix(guide,"file:///"));g_assert_true(g_str_has_prefix(stress,"file:///"));
    lilt_backend=FORCE_CPU;enable_local_scripts=TRUE;
    g_timeout_add(90,drive,NULL);browser(1,argv,guide);g_free(guide);g_free(stress);
    return passed?0:1;
}
