#define _POSIX_C_SOURCE 200809L
#include "../player.h"
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>

static char *mp4, *webm, *bad;
static GtkWidget *child(GtkWidget *w,int index) {
    GList *list=gtk_container_get_children(GTK_CONTAINER(w));
    GtkWidget *selected=g_list_nth_data(list,index);
    g_list_free(list);
    g_assert_nonnull(selected);
    return selected;
}
static void spin(unsigned ms) {
    gint64 until=g_get_monotonic_time()+ms*1000;
    do {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1500);
    } while (g_get_monotonic_time()<until);
}
static gboolean play_bytes;
static GtkWidget *launch(const char *path) {
    GError *err=NULL;
    gboolean ok=FALSE;
    if (play_bytes) {
        char *contents=NULL;
        gsize n=0;
        g_assert_true(g_file_get_contents(path,&contents,&n,&err));
        GBytes *bytes=g_bytes_new_take(contents,n);
        ok=lilt_player_open_bytes(NULL,bytes,g_str_has_suffix(path,".mp4") ? "video/mp4" : "video/webm",&err);
        g_bytes_unref(bytes);
    } else ok=lilt_player_open(NULL,path,&err);
    g_assert_no_error(err);
    g_assert_true(ok);
    GList *list=gtk_window_list_toplevels();
    GtkWidget *win=NULL;
    for (GList *it=list;it;it=it->next)
        if (!g_strcmp0(gtk_window_get_title(GTK_WINDOW(it->data)),"Lilt · Local video"))
            win=it->data;
    g_list_free(list);
    g_assert_nonnull(win);
    return win;
}
static void pixel(GtkWidget *win, guint8 *value) {
    GtkWidget *view=child(gtk_bin_get_child(GTK_BIN(win)),0);
    int x=0,y=0;
    g_assert_true(gtk_widget_translate_coordinates(view,win,
        gtk_widget_get_allocated_width(view)/2,gtk_widget_get_allocated_height(view)/2,&x,&y));
    GdkPixbuf *p=gdk_pixbuf_get_from_window(gtk_widget_get_window(win),x,y,1,1);
    g_assert_nonnull(p);
    memcpy(value,gdk_pixbuf_get_pixels(p),3);
    g_object_unref(p);
}
static const char *label(GtkWidget *bar,int i) {
    return gtk_label_get_text(GTK_LABEL(child(bar,i)));
}
static void click(GtkWidget *bar,int i) {
    gtk_button_clicked(GTK_BUTTON(child(bar,i)));
}
static void reject(void) {
    const char *paths[]={NULL, "relative.mp4", "https://example.invalid/file.mp4",
                         "/does/not/exist/anything.webm", "/tmp/file.m3u8", "/dev/null"};
    for (unsigned i=0;i<G_N_ELEMENTS(paths);i++) {
        GError *error=NULL;
        g_assert_false(lilt_player_open(NULL,paths[i],&error));
        g_assert_nonnull(error);
        g_error_free(error);
    }
    unlink(bad);
    g_assert_cmpint(symlink(webm,bad),==,0);
    g_assert_false(lilt_player_open(NULL,bad,NULL));
    unlink(bad);
    g_assert_cmpint(mkfifo(bad,0600),==,0);
    g_assert_false(lilt_player_open(NULL,bad,NULL));
    unlink(bad);
    g_assert_true(g_file_set_contents(bad,"#EXTM3U\nfile:///x\n",-1,NULL));
    g_assert_false(lilt_player_open(NULL,bad,NULL));
    unlink(bad);
}
static void play(gconstpointer data) {
    const char *file=data;
    GtkWidget *win=launch(file);
    GtkWidget *bar=child(gtk_bin_get_child(GTK_BIN(win)),1);
    guint8 v[3];
    gboolean red=FALSE,blue=FALSE;
    for (int i=0;i<140;i++) {
        spin(20);
        pixel(win,v);
        if (!red && v[0]>200 && v[2]<30) {
            red=TRUE;
            click(bar,0);
            g_assert_cmpstr(label(bar,5),==,"Paused");
            spin(650);
            pixel(win,v);
            g_assert_cmpuint(v[0],>,200);
            click(bar,0);
        }
        if (red && v[2]>200 && v[0]<30) { blue=TRUE; break; }
    }
    g_test_message("Red=%d blue=%d state=%s",red,blue,label(bar,5));
    g_assert_true(red && blue);
    click(bar,1);
    spin(80);
    pixel(win,v);
    for (int i=0;i<3;i++) g_assert_cmpuint(v[i],==,0);
    g_assert_cmpstr(label(bar,5),==,"Stopped");
    click(bar,0);
    for (int i=0;i<100;i++) {
        spin(15);pixel(win,v);
        if (v[0]>200) break;
    }
    g_assert_cmpuint(v[0],>,200);
    click(bar,3);
    g_assert_cmpstr(label(bar,4),==,"00:05");
    for (int i=0;i<100;i++) {
        spin(15);pixel(win,v);
        if (v[1]>200 && v[0]<30) break;
    }
    g_assert_cmpuint(v[1],>,200);
    for (int i=0;i<100 && strcmp(label(bar,5),"Ended");i++) spin(20);
    g_assert_cmpstr(label(bar,5),==,"Ended");
    click(bar,2);
    gtk_widget_destroy(win);
    spin(100);
}
static void bytes_reject(void) {
    GBytes *tiny = g_bytes_new_static("a",1);
    g_assert_false(lilt_player_open_bytes(NULL,NULL,"video/mp4",NULL));
    g_assert_false(lilt_player_open_bytes(NULL,tiny,"video/mp4",NULL));
    g_assert_false(lilt_player_open_bytes(NULL,tiny,NULL,NULL));
    g_bytes_unref(tiny);
    GBytes *spoof = g_bytes_new_static("abcdftypmp42",12);
    g_assert_false(lilt_player_open_bytes(NULL,spoof,"video/webm",NULL));
    g_assert_false(lilt_player_open_bytes(NULL,spoof,"text/html",NULL));
    g_bytes_unref(spoof);
    gsize len=16*1024*1024+1;
    char *p=g_malloc0(len);
    memcpy(p+4,"ftyp",4);
    GBytes *large=g_bytes_new_take(p,len);
    g_assert_false(lilt_player_open_bytes(NULL,large,"video/mp4",NULL));
    g_bytes_unref(large);
}
static void play_clip(gconstpointer p) {
    play_bytes=TRUE;
    play(p);
    play_bytes=FALSE;
}
static void invalid(void) {
    g_assert_true(g_file_set_contents(bad,"\0\0\0\x18""ftypmp42badcontent",21,NULL));
    GtkWidget *win=launch(bad);
    GtkWidget *bar=child(gtk_bin_get_child(GTK_BIN(win)),1);
    for (int i=0;i<100 && !g_str_has_prefix(label(bar,5),"Could not decode");i++) spin(20);
    g_assert_true(g_str_has_prefix(label(bar,5),"Could not decode"));
    gtk_widget_destroy(win);
    unlink(bad);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    gtk_init(&argc,&argv);
    char *root=g_get_current_dir();
    mp4=g_build_filename(root,"build","media-player","fixture.mp4",NULL);
    webm=g_build_filename(root,"build","media-player","fixture.webm",NULL);
    bad=g_build_filename(root,"build","media-player","invalid.mp4",NULL);
    g_test_add_func("/player/reject",reject);
    g_test_add_func("/player/decode-error",invalid);
    g_test_add_data_func("/player/mp4",mp4,play);
    g_test_add_data_func("/player/webm",webm,play);
    g_test_add_func("/bytes/reject",bytes_reject);
    g_test_add_data_func("/bytes/mp4",mp4,play_clip);
    g_test_add_data_func("/bytes/webm",webm,play_clip);
    int status=g_test_run();
    g_free(mp4);g_free(webm);g_free(bad);g_free(root);
    return status;
}
