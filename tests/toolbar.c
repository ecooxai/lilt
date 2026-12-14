/* Exercise only this process's native windows, on a disposable X display.
 * Build via make -f Makefile -f tests/toolbar.mk build/toolbar-test;
 * run with xvfb-run -a -n 250 -s '-screen 0 1280x900x24' build/toolbar-test. */
#include "src/browser.c"

static App *window_app(void){
    GList *tops=gtk_window_list_toplevels();App *app=NULL;
    for(GList *w=tops;w&&!app;w=w->next){
        GtkWidget *box=gtk_bin_get_child(GTK_BIN(w->data));
        if(!GTK_IS_BOX(box))continue;
        GList *items=gtk_container_get_children(GTK_CONTAINER(box));
        for(GList *i=items;i;i=i->next)if(GTK_IS_NOTEBOOK(i->data)){
            GtkWidget *panel=gtk_notebook_get_nth_page(i->data,0);
            Tab *t=panel?g_object_get_data(G_OBJECT(panel),"tab"):NULL;
            if(t)app=t->app;
        }
        g_list_free(items);
    }
    g_list_free(tops);return app;
}

static void shortcut(App *a,guint key,guint modifiers){
    GdkEventKey e={.type=GDK_KEY_PRESS,.state=modifiers,.keyval=key};
    g_assert_true(keys(a->window,&e,a));
}

static unsigned phase;
static gboolean inspect_ui(gpointer data){
    (void)data; App *a=window_app();if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);
    if(!t||!t->doc||t->cancel||!t->cache)return G_SOURCE_CONTINUE;
    GtkWidget *menu=GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(a->more_button)));
    gboolean open=gtk_widget_get_mapped(menu);
    switch(phase){
    case 0:
        g_assert_false(open);
        g_assert_false(gtk_widget_get_visible(a->record_button));
        g_assert_cmpstr(atk_object_get_name(gtk_widget_get_accessible(a->more_button)),==,"More");
        g_assert_cmpint(gtk_widget_get_allocated_width(a->address),>,620);
        shortcut(a,GDK_KEY_F10,0);
        break;
    case 1:
    case 4:
        g_assert_true(open);
        g_assert_true(gtk_window_get_focus(GTK_WINDOW(a->window))==a->first_action);
        shortcut(a,GDK_KEY_Escape,0);
        break;
    case 2:
        g_assert_false(open);
        g_assert_true(gtk_window_get_focus(GTK_WINDOW(a->window))==a->more_button);
        gtk_window_resize(GTK_WINDOW(a->window),375,680);
        break;
    case 3:
        g_assert_cmpint(gtk_widget_get_allocated_width(a->window),==,375);
        g_assert_cmpint(gtk_widget_get_allocated_width(a->address),>=,175);
        g_assert_cmpstr(gtk_entry_get_text(GTK_ENTRY(a->address)),==,t->url);
        shortcut(a,GDK_KEY_f,GDK_MOD1_MASK);
        break;
    case 5:
        g_assert_false(open);
        gtk_button_clicked(GTK_BUTTON(a->more_button));
        break;
    case 6:
        g_assert_true(open);
        gtk_button_clicked(GTK_BUTTON(a->first_action));
        break;
    case 7:
        g_assert_false(open);
        g_assert_cmpint(gtk_notebook_get_n_pages(GTK_NOTEBOOK(a->book)),==,2);
        shortcut(a,GDK_KEY_f,GDK_CONTROL_MASK);
        break;
    case 8:
        g_assert_true(gtk_widget_get_mapped(t->findbar));
        g_assert_cmpint(gtk_widget_get_allocated_width(a->window),==,375);
        shortcut(a,GDK_KEY_Escape,0);
        shortcut(a,GDK_KEY_l,GDK_CONTROL_MASK);
        g_assert_true(gtk_window_get_focus(GTK_WINDOW(a->window))==a->address);
        /* Layout and focus only: do not open devices or create files. */
        gtk_button_set_label(GTK_BUTTON(a->record_button),"● Stop");
        gtk_widget_set_name(a->record_button,"stop-recording");
        gtk_widget_show(a->record_button);
#ifdef LILT_MEDIA
        gtk_button_set_label(GTK_BUTTON(a->virtual_badge),"Virtual video · Stop");
        gtk_widget_show(a->virtual_badge);
#endif
        break;
    case 9:
        g_assert_cmpint(gtk_widget_get_allocated_width(a->window),==,375);
        g_assert_true(gtk_widget_get_mapped(a->record_button));
        shortcut(a,GDK_KEY_F6,0);shortcut(a,GDK_KEY_F6,0);
        g_assert_true(gtk_window_get_focus(GTK_WINDOW(a->window))==a->record_button);
#ifdef LILT_MEDIA
        g_assert_true(gtk_widget_get_mapped(a->virtual_badge));
        shortcut(a,GDK_KEY_F6,0);
        g_assert_true(gtk_window_get_focus(GTK_WINDOW(a->window))==a->virtual_badge);
        gtk_widget_hide(a->virtual_badge);
#endif
        gtk_widget_hide(a->record_button);
        gtk_window_resize(GTK_WINDOW(a->window),320,640);
        break;
    case 10:
        g_assert_cmpint(gtk_widget_get_allocated_width(a->window),==,320);
        g_assert_cmpint(gtk_widget_get_allocated_width(a->address),>=,125);
        g_print("Toolbar: keyboard, focus, 320/375 px, tabs, find and stop indicators passed.\n");
        phase++;
        gtk_widget_destroy(a->window);
        return G_SOURCE_REMOVE;
    }
    phase++;
    return G_SOURCE_CONTINUE;
}

int main(int argc,char **argv){
    lilt_backend=FORCE_CPU;
    g_timeout_add(360,inspect_ui,NULL);
    int rc=browser(argc,argv,"about:home");
    return rc||phase!=11;
}
