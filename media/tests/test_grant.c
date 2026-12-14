#define _POSIX_C_SOURCE 200809L
#include "../media.c"
#include <string.h>
#include <unistd.h>

static const char uri[]="file:///project/virtual-input%20demo.html";
static int changed_count;
static void changed_source(gpointer data) {
    int *n=data;
    ++*n;
}

static void setup(void) {
    lilt_media_show(NULL);
    gtk_switch_set_active(GTK_SWITCH(studio.switcher),TRUE);
    g_assert_cmpuint(lilt_grant_available(),==,5);
}
static void clear(void) {
    gtk_switch_set_active(GTK_SWITCH(studio.switcher),FALSE);
    gtk_widget_destroy(studio.dialog);
    g_assert_cmpuint(lilt_grant_available(),==,0);
}

static GtkWidget *find_button(GtkWidget *root,const char *caption) {
    if (GTK_IS_CHECK_BUTTON(root) &&
        !g_strcmp0(gtk_button_get_label(GTK_BUTTON(root)),caption)) return root;
    if (!GTK_IS_CONTAINER(root)) return NULL;
    GList *children=gtk_container_get_children(GTK_CONTAINER(root));
    GtkWidget *found=NULL;
    for (GList *p=children;p&&!found;p=p->next) found=find_button(p->data,caption);
    g_list_free(children);
    return found;
}
enum { CHECK_CAMERA=1, CHECK_MIC=2, CANCEL=4, SWITCH=8, CLOSED=16, OFF=32 };
static gboolean respond(gpointer data) {
    guint request=GPOINTER_TO_UINT(data);
    GList *windows=gtk_window_list_toplevels();
    GtkDialog *dialog=NULL;
    for (GList *p=windows;p;p=p->next) {
        if (GTK_IS_DIALOG(p->data) &&
            !g_strcmp0(gtk_window_get_title(GTK_WINDOW(p->data)),"Virtual input for this tab"))
            dialog=GTK_DIALOG(p->data);
    }
    g_list_free(windows);
    g_assert_nonnull(dialog);
    GtkWidget *camera=find_button(GTK_WIDGET(dialog),studio.video.kind==LILT_DARK ?
            "Camera · Black" : "Camera · Blue");
    GtkWidget *mic=find_button(GTK_WIDGET(dialog),"Microphone · Silence");
    GtkWidget *allow=gtk_dialog_get_widget_for_response(dialog,GTK_RESPONSE_ACCEPT);
    GtkWidget *deny=gtk_dialog_get_widget_for_response(dialog,GTK_RESPONSE_CANCEL);
    g_assert_true(gtk_window_get_default_widget(GTK_WINDOW(dialog))==deny);
    g_assert_cmpstr(gtk_button_get_label(GTK_BUTTON(allow)),==,"Allow for this page");
    g_assert_nonnull(camera); g_assert_nonnull(mic);
    g_assert_false(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(camera)));
    g_assert_false(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(mic)));
    g_assert_false(gtk_widget_get_sensitive(allow));
    if (request&CHECK_CAMERA) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(camera),TRUE);
    if (request&CHECK_MIC) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(mic),TRUE);
    g_assert_cmpint(gtk_widget_get_sensitive(allow),==,!!(request&3));
    if (request&SWITCH) gtk_combo_box_set_active(GTK_COMBO_BOX(studio.camera),1);
    if (request&OFF) gtk_switch_set_active(GTK_SWITCH(studio.switcher),FALSE);
    if (request&CLOSED) gtk_widget_destroy(GTK_WIDGET(dialog));
    else gtk_dialog_response(dialog,(request&CANCEL)?GTK_RESPONSE_CANCEL:GTK_RESPONSE_ACCEPT);
    return G_SOURCE_REMOVE;
}
static guint ask(LiltGrant *out,guint request) {
    g_idle_add(respond,GUINT_TO_POINTER(request));
    return lilt_grant_prompt(GTK_WINDOW(studio.dialog),out,uri,1);
}
static void denied(void) {
    LiltGrant grant={0};
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,0);
    g_assert_cmpuint(lilt_grant_prompt(NULL,&grant,uri,1),==,0);
    setup();
    const char *rejected[]={NULL,"","file:///","file://localhost/tmp/a",
        "file:////host/demo","file:///a#b","file:///a?x=4","file:///a\\b","file:///bad%00x",
        "file:///path\nx","https://example.invalid/fake","http://127.0.0.1/",
        "file:///bad%0Aname","data:text/html,test","file:missing"};
    for (gsize i=0;i<G_N_ELEMENTS(rejected);++i)
        g_assert_cmpuint(lilt_grant_prompt(NULL,&grant,rejected[i],1),==,0);
    g_assert_cmpuint(lilt_grant_prompt(NULL,&grant,uri,0),==,0);
    g_assert_cmpuint(ask(&grant,CHECK_CAMERA|CANCEL),==,0);
    g_assert_cmpuint(ask(&grant,CHECK_MIC|CLOSED),==,0);
    g_assert_cmpuint(ask(&grant,0),==,0);
    clear();
}
static void scopes(void) {
    setup();
    LiltGrant grant={0};
    g_assert_cmpuint(ask(&grant,CHECK_CAMERA),==,1);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,1);
    g_assert_cmpuint(ask(&grant,CHECK_MIC),==,4);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,4);
    g_assert_cmpuint(ask(&grant,CHECK_CAMERA|CHECK_MIC),==,5);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,5);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,2),==,0);
    g_assert_cmpuint(lilt_grant_flags(&grant,"file:///project/other.html",1),==,0);
    g_assert_cmpuint(lilt_grant_flags(&grant,"https://example.invalid/",1),==,0);
    lilt_grant_revoke(&grant);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,0);
    clear();
}
static void revisions(void) {
    setup();
    LiltGrant grant={0};
    changed_count=0;
    gulong watcher=lilt_grant_watch(changed_source,&changed_count);
    g_assert_cmpuint(watcher,>,0);
    g_assert_cmpuint(ask(&grant,CHECK_CAMERA),==,1);
    gtk_widget_destroy(studio.dialog);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,1);
    lilt_media_show(NULL);
    g_assert_cmpint(changed_count,==,0);
    gtk_combo_box_set_active(GTK_COMBO_BOX(studio.camera),1);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,0);
    gtk_combo_box_set_active(GTK_COMBO_BOX(studio.camera),0);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,0);
    g_assert_cmpint(changed_count,==,2);
    g_assert_cmpuint(ask(&grant,CHECK_CAMERA|SWITCH),==,0);
    g_assert_cmpuint(ask(&grant,CHECK_CAMERA|CHECK_MIC),==,6);
    g_assert_cmpuint(lilt_grant_flags(&grant,uri,1),==,6);
    LiltGrant previous=grant;
    g_assert_cmpuint(ask(&grant,CHECK_MIC|OFF),==,0);
    g_assert_cmpint(changed_count,==,4);
    g_assert_cmpuint(lilt_grant_flags(&previous,uri,1),==,0);
    lilt_grant_unwatch(watcher);
    setup();
    g_assert_cmpuint(lilt_grant_flags(&previous,uri,1),==,0);
    clear();
    g_assert_cmpint(changed_count,==,4);
}
static void file_modes(void) {
    static const char black[]="YUV4MPEG2 W2 H2 F2:1 Ip C420jpeg\nFRAME\n"
                              "\x10\x10\x10\x10\x80\x80";
    static const guint8 silent[]={
        'R','I','F','F',38,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
        1,0,1,0,0x80,0xbb,0,0,0x00,0x77,1,0,2,0,16,0,'d','a','t','a',2,0,0,0,0,0
    };
    char *name=g_build_filename(g_get_tmp_dir(),"fixture",NULL);
    for (int camera=0;camera<2;++camera) {
        setup();
        LiltGrant granted={0},second={0};
        g_assert_cmpuint(ask(&granted,CHECK_CAMERA|CHECK_MIC),==,5);
        g_assert_true(g_file_set_contents(name,camera?black:(const char *)silent,
                                          camera?sizeof black-1:sizeof silent,NULL));
        load_path(&studio,camera?LILT_Y4M:LILT_WAV,g_strdup(name));
        g_assert_cmpuint(lilt_grant_available(),==,0);
        g_assert_cmpuint(lilt_grant_flags(&granted,uri,1),==,0);
        while (studio.pending) g_main_context_iteration(NULL,TRUE);
        g_assert_nonnull(camera?studio.video.clip:studio.audio.clip);
        g_assert_cmpuint(lilt_grant_available(),==,0);
        g_assert_cmpuint(lilt_grant_prompt(NULL,&second,uri,1),==,0);
        gtk_combo_box_set_active(GTK_COMBO_BOX(camera?studio.camera:studio.mic),0);
        g_assert_cmpuint(lilt_grant_available(),==,5);
        g_assert_cmpuint(lilt_grant_flags(&granted,uri,1),==,0);
        clear();
    }
    unlink(name);
    g_free(name);
}
int main(int argc,char **argv) {
    alarm(20);
    g_test_init(&argc,&argv,NULL);
    gtk_init(&argc,&argv);
    g_test_add_func("/grant/default-deny",denied);
    g_test_add_func("/grant/document-scope",scopes);
    g_test_add_func("/grant/studio-epoch",revisions);
    g_test_add_func("/grant/file-modes",file_modes);
    int result=g_test_run();
    alarm(0);
    return result;
}
