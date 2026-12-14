/* Exercise the real GTK Settings controls entirely within a test profile. */
#include <stdio.h>
#include "../src/browser.c"
typedef struct {ScriptEngine old,next;gboolean save,capture;} Rotation;
static gboolean select_vm(gpointer data){
    Rotation *r=data;
    GList *list=gtk_window_list_toplevels();
    for(GList *p=list;p;p=p->next){
        GtkWidget *dialog=p->data;
        GtkComboBox *option=g_object_get_data(G_OBJECT(dialog),"js-engine");
        if(!option||!gtk_widget_get_mapped(dialog))continue;
        g_assert_cmpstr(gtk_combo_box_get_active_id(option),==,engine_name(r->old));
        g_assert_true(gtk_combo_box_set_active_id(option,engine_name(r->next)));
        g_assert_false(gtk_combo_box_set_active_id(option,"../../unknown"));
        if(r->capture){
            GdkWindow *w=gtk_widget_get_window(dialog);
            g_autoptr(GdkPixbuf) pix=gdk_pixbuf_get_from_window(w,0,0,gdk_window_get_width(w),gdk_window_get_height(w));
            g_assert_nonnull(pix);
            g_assert_true(gdk_pixbuf_save(pix,"tmp/Lilt-Astra63-Dot-V8-settings.png","png",NULL,NULL));
        }
        gtk_dialog_response(GTK_DIALOG(dialog),r->save?GTK_RESPONSE_ACCEPT:GTK_RESPONSE_CANCEL);
        g_list_free(list);return G_SOURCE_REMOVE;
    }
    g_list_free(list);return G_SOURCE_CONTINUE;
}
static void turn(App *app,ScriptEngine before,ScriptEngine next,gboolean save,gboolean capture){
    Rotation r={before,next,save,capture};
    g_assert_cmpint(engine_read(),==,before);
    g_timeout_add(140,select_vm,&r);
    settings(NULL,app);
    g_assert_cmpint(engine_read(),==,save?next:before);
}
int main(int argc,char **argv){
    g_assert_true(g_str_has_suffix(g_get_user_config_dir(),"/lilt-v8-test-profile"));
    g_assert_true(engine_available(SCRIPT_V8));g_assert_true(engine_available(SCRIPT_QUICKJS));
    gtk_init(&argc,&argv);App a={.alive=TRUE};
    a.window=gtk_window_new(GTK_WINDOW_TOPLEVEL);a.book=gtk_notebook_new();
    gtk_container_add(GTK_CONTAINER(a.window),a.book);gtk_widget_show_all(a.window);
    ScriptEngine initial=engine_default(),opposite=initial==SCRIPT_V8?SCRIPT_QUICKJS:SCRIPT_V8;
    g_assert_cmpint(engine_read(),==,initial);
    turn(&a,initial,opposite,FALSE,FALSE);
    engine_begin();turn(&a,initial,opposite,TRUE,FALSE);
    g_assert_cmpint(engine_current(),==,initial);engine_end();
    engine_begin();g_assert_cmpint(engine_current(),==,opposite);engine_end();
    turn(&a,opposite,initial,TRUE,FALSE);
    turn(&a,initial,SCRIPT_V8,TRUE,TRUE);
    g_assert_cmpint(engine_current(),==,SCRIPT_V8);
    g_assert_false(engine_save(SCRIPT_INVALID,NULL));
    gtk_widget_destroy(a.window);
    puts("Two GTK engine choices, cancel, save, per-load snapshot and reset passed");
    return 0;
}
