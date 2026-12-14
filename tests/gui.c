/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE;
static void shortcut(App *a,guint key,guint mods){
    GdkEventKey ev={.type=GDK_KEY_PRESS,.state=mods,.keyval=key};
    g_assert_true(keys(a->window,&ev,a));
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
    if(++ticks>180){g_printerr("Timeout at %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);if(!t||t->cancel||!t->cache||!t->doc)return G_SOURCE_CONTINUE;
    if(g_getenv("LILT_REQUIRE_CAIRO")){
        g_assert_true(t->view==t->cpu);
        g_assert_true(gtk_widget_get_mapped(t->cpu));
        g_assert_true(gtk_stack_get_visible_child(GTK_STACK(t->stack))==t->cpu);
        g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(a->device)),==,"CPU  ·  Cairo");
        if(t->gl&&gtk_widget_get_realized(t->gl))
            g_assert_nonnull(gtk_gl_area_get_error(GTK_GL_AREA(t->gl)));
        if(phase==0){
            g_assert_nonnull(t->gl);
            g_assert_nonnull(gtk_gl_area_get_error(GTK_GL_AREA(t->gl)));
            g_print("CPU fallback: normal GTK launch, GL adapter creation failed, mapped Cairo view\n");
        }
    }
    g_print("step=%d title=%s links=%u tabs=%d scroll=%.0f\n",phase,t->doc->title,t->doc->links->len,
        gtk_notebook_get_n_pages(GTK_NOTEBOOK(a->book)),gtk_adjustment_get_value(t->scroll));
    switch(phase++){
    case 0: {
        g_assert_cmpstr(t->doc->title,==,"Local field notes");g_assert_cmpuint(t->doc->links->len,>=,3);
        Link first=g_array_index(t->doc->links,Link,0);GdkEventButton ev={.button=1,.x=first.x+2,.y=first.y+2};
        g_assert_true(click(t->view,&ev,t));break;
    }
    case 1:g_assert_cmpstr(t->doc->title,==,"Second stop");gtk_button_clicked(GTK_BUTTON(a->back));break;
    case 2:g_assert_cmpstr(t->doc->title,==,"Local field notes");shortcut(a,GDK_KEY_End,0);break;
    case 3:g_assert_cmpfloat(gtk_adjustment_get_value(t->scroll),>,1);shortcut(a,GDK_KEY_Right,GDK_MOD1_MASK);break;
    case 4:g_assert_cmpstr(t->doc->title,==,"Second stop");shortcut(a,GDK_KEY_t,GDK_CONTROL_MASK);break;
    case 5:g_assert_cmpint(gtk_notebook_get_n_pages(GTK_NOTEBOOK(a->book)),==,2);shortcut(a,GDK_KEY_plus,GDK_CONTROL_MASK);break;
    case 6:g_assert_cmpfloat(t->zoom,>,1);shortcut(a,GDK_KEY_w,GDK_CONTROL_MASK);break;
    case 7:g_assert_cmpstr(t->doc->title,==,"Second stop");shortcut(a,GDK_KEY_l,GDK_CONTROL_MASK);
        gtk_entry_set_text(GTK_ENTRY(a->address),"about:home");g_signal_emit_by_name(a->address,"activate");break;
    case 8:g_assert_true(g_str_has_prefix(t->doc->title,"Start"));shortcut(a,GDK_KEY_r,GDK_CONTROL_MASK);break;
    case 9:g_assert_true(g_str_has_prefix(t->doc->title,"Start"));shortcut(a,GDK_KEY_Left,GDK_MOD1_MASK);break;
    case 10:g_assert_cmpstr(t->doc->title,==,"Second stop");shortcut(a,GDK_KEY_Left,GDK_MOD1_MASK);break;
    case 11:g_assert_cmpstr(t->doc->title,==,"Local field notes");g_assert_cmpfloat(gtk_adjustment_get_value(t->scroll),>,1);
        shortcut(a,GDK_KEY_f,GDK_CONTROL_MASK);gtk_entry_set_text(GTK_ENTRY(t->findbox),"END");break;
    case 12:g_assert_true(gtk_widget_get_visible(t->findbar));g_assert_nonnull(t->doc->find_y);
        g_assert_cmpuint(t->doc->find_y->len,==,2);g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(t->tally)),==,"1 / 2");
        shortcut(a,GDK_KEY_F3,0);break;
    case 13:g_assert_cmpuint(t->doc->find_active,==,1);g_assert_cmpfloat(gtk_adjustment_get_value(t->scroll),>,1);
        shortcut(a,GDK_KEY_F3,GDK_SHIFT_MASK);break;
    case 14:g_assert_cmpuint(t->doc->find_active,==,0);
        shortcut(a,GDK_KEY_Escape,0);g_assert_false(gtk_widget_get_visible(t->findbar));g_assert_null(t->doc->find_y);
        shortcut(a,GDK_KEY_k,GDK_CONTROL_MASK);g_assert_cmpstr(gtk_entry_get_text(GTK_ENTRY(a->address)),==,"? ");
        shortcut(a,GDK_KEY_Escape,0);g_assert_cmpstr(gtk_entry_get_text(GTK_ENTRY(a->address)),==,t->url);passed=TRUE;
        gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv){
    char *url=navigation_url(NULL,"examples/index.html");g_assert_nonnull(url);
    g_timeout_add(120,drive,NULL);
    browser(argc,argv,url);g_free(url);return passed?0:1;
}

