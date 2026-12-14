#include <stdio.h>
/* Tests the actual Settings widgets and file state in an isolated test profile. */
#include "../src/browser.c"

static guint step;
static const char *action;
static const char *custom="Lilt QA/1.0 (demo; locale=en-US)";
static gboolean drive(gpointer unused) {
    (void)unused;
    g_assert_cmpuint(++step, <, 20);
    GList *tops=gtk_window_list_toplevels();
    for(GList *p=tops;p;p=p->next){
        GtkWidget *dialog=p->data;
        GtkEntry *entry=g_object_get_data(G_OBJECT(dialog),"user-agent");
        if(!entry||!gtk_widget_get_mapped(dialog))continue;
        const char *value=gtk_entry_get_text(entry);
        int answer=GTK_RESPONSE_ACCEPT;
        if(!strcmp(action,"save")){
            g_assert_cmpstr(value,==,ua_default());
            GdkWindow *w=gtk_widget_get_window(dialog);
            GdkPixbuf *pix=gdk_pixbuf_get_from_window(w,0,0,gdk_window_get_width(w),gdk_window_get_height(w));
            if(pix){
                g_assert_true(gdk_pixbuf_save(pix,"tmp/user-agent-dialog.png","png",NULL,NULL));
                g_object_unref(pix);
            }
            gtk_entry_set_text(entry,custom);
        }else if(!strcmp(action,"cancel")){
            g_assert_cmpstr(value,==,custom);
            gtk_entry_set_text(entry,"Cancelled Agent");
            answer=GTK_RESPONSE_CANCEL;
        }else if(!strcmp(action,"reset")){
            g_assert_cmpstr(value,==,custom);
            gtk_button_clicked(GTK_BUTTON(g_object_get_data(G_OBJECT(dialog),"reset-ua")));
            g_assert_cmpstr(gtk_entry_get_text(entry),==,ua_default());
        }else g_assert_not_reached();
        gtk_dialog_response(GTK_DIALOG(dialog),answer);
        g_list_free(tops);return G_SOURCE_REMOVE;
    }
    g_list_free(tops);return G_SOURCE_CONTINUE;
}

int main(int argc,char **argv){
    g_assert_cmpint(argc,==,2);
    g_assert_nonnull(g_getenv("LILT_TEST_ISOLATED_UA"));
    g_assert_true(g_str_has_suffix(g_get_user_config_dir(),"/lilt-ua-profile"));
    action=argv[1];
    if(!strcmp(action,"default")){puts(ua_default());return 0;}
    if(!strcmp(action,"boundaries")){
        char bound[515];memset(bound,'A',sizeof bound);bound[514]=0;
        const char *rejected[]={""," ", " one","two ", "a\tb","a\rb", "a\nb","a\x7f", "é",bound, NULL};
        for(int i=0;rejected[i];i++){
            GError *err=NULL;
            g_assert_false(ua_save(rejected[i],&err));
            g_assert_nonnull(err);g_clear_error(&err);
        }
        bound[512]=0;
        ua_begin();
        g_assert_cmpstr(ua_current(),==,custom);
        g_assert_true(ua_save(bound,NULL));
        g_assert_cmpstr(ua_current(),==,custom);ua_end();
        ua_begin();g_assert_cmpstr(ua_current(),==,bound);ua_end();
        g_assert_true(ua_save(custom,NULL));
        return 0;
    }
    gtk_init(&argc,&argv);
    App a={0};a.alive=TRUE;
    a.window=gtk_window_new(GTK_WINDOW_TOPLEVEL);a.book=gtk_notebook_new();
    gtk_container_add(GTK_CONTAINER(a.window),a.book);
    gtk_widget_show_all(a.window);
    g_timeout_add(180,drive,NULL);settings(NULL,&a);gtk_widget_destroy(a.window);
    return 0;
}

