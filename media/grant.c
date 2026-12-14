#include "grant_internal.h"
#include <string.h>

/* No filenames, clips, device identifiers, persistent permission database or
 * web-exposed UI entry points. The epoch invalidates even copies of a grant
 * when a user changes a source and then changes it back. */
static guint eligible;
static guint64 epoch=1;
static GSimpleAction *updates;
static gboolean prompting;

typedef struct {
    void (*changed)(gpointer);
    gpointer data;
} Listener;

static void notify(GSimpleAction *action, GVariant *value, gpointer data) {
    (void)action; (void)value;
    Listener *listener=data;
    listener->changed(listener->data);
}
static void release_listener(gpointer data, GClosure *closure) {
    (void)closure;
    g_free(data);
}
gulong lilt_grant_watch(void (*changed)(gpointer), gpointer data) {
    if (!changed) return 0;
    if (!updates) updates=g_simple_action_new("virtual-input-change", NULL);
    Listener *listener=g_new(Listener,1);
    *listener=(Listener){changed,data};
    return g_signal_connect_data(updates,"activate",G_CALLBACK(notify),listener,
                                 release_listener,0);
}
void lilt_grant_unwatch(gulong id) {
    if (updates && id && g_signal_handler_is_connected(updates,id))
        g_signal_handler_disconnect(updates,id);
}

void lilt_grant_studio_update(guint available) {
    if (available!=(LILT_GRANT_BLUE|LILT_GRANT_SILENCE) &&
        available!=(LILT_GRANT_BLACK|LILT_GRANT_SILENCE)) available=0;
    if (available==eligible) return;
    eligible=available;
    if (!++epoch) ++epoch;
    if (updates) g_action_activate(G_ACTION(updates),NULL);
}
guint lilt_grant_available(void) { return eligible; }

void lilt_grant_revoke(LiltGrant *grant) {
    if (grant) *grant=(LiltGrant){0};
}

/* This policy never opens a path. The URL is a second binding in addition to
 * browser-assigned document identity, not proof of local trust on its own. */
static gboolean local_binding(const char *url, guint8 digest[32]) {
    if (!url || !g_str_has_prefix(url,"file:///") || !url[8] || url[8]=='/' ||
        strlen(url)>4096 || !g_utf8_validate(url,-1,NULL) || strpbrk(url,"?#\\")) return FALSE;
    for (const char *p=url; *p; p=g_utf8_next_char(p)) {
        gunichar c=g_utf8_get_char(p);
        if (g_unichar_iscntrl(c) || g_unichar_type(c)==G_UNICODE_FORMAT) return FALSE;
    }
    char *host=NULL;
    char *path=g_filename_from_uri(url,&host,NULL);
    gboolean ok=path && (!host || !*host) && path[0]=='/' && path[1] && path[1]!='/' &&
                !strchr(path,'\\') && !strpbrk(path,"\r\n");
    g_free(host);
    g_free(path);
    if (!ok) return FALSE;
    GChecksum *sum=g_checksum_new(G_CHECKSUM_SHA256);
    if (!sum) return FALSE;
    g_checksum_update(sum,(const guchar *)url,-1);
    gsize size=32;
    g_checksum_get_digest(sum,digest,&size);
    g_checksum_free(sum);
    return size==32;
}

guint lilt_grant_flags(const LiltGrant *grant, const char *url, guint64 doc_id) {
    if (!grant || !grant->flags || !doc_id || grant->doc_id!=doc_id ||
        grant->revision!=epoch || (grant->flags & ~eligible)) return 0;
    guint8 digest[32];
    return local_binding(url,digest) && !memcmp(grant->url_digest,digest,sizeof digest)
           ? grant->flags : 0;
}

typedef struct {
    GtkDialog *dialog;
    GtkToggleButton *camera, *mic;
} Choices;
static void choice_changed(GtkToggleButton *button, gpointer data) {
    (void)button;
    Choices *c=data;
    gtk_dialog_set_response_sensitive(c->dialog,GTK_RESPONSE_ACCEPT,
        gtk_toggle_button_get_active(c->camera) || gtk_toggle_button_get_active(c->mic));
}
static GtkWidget *line(GtkWidget *box, const char *text) {
    GtkWidget *widget=gtk_label_new(text);
    gtk_label_set_line_wrap(GTK_LABEL(widget),TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(widget),PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(widget),52);
    gtk_label_set_xalign(GTK_LABEL(widget),0);
    gtk_box_pack_start(GTK_BOX(box),widget,FALSE,FALSE,0);
    return widget;
}

guint lilt_grant_prompt(GtkWindow *parent, LiltGrant *out, const char *url, guint64 doc_id) {
    lilt_grant_revoke(out);
    LiltGrant picked={.doc_id=doc_id,.revision=epoch};
    if (!out || !eligible || !doc_id || prompting || !local_binding(url,picked.url_digest))
        return 0;
    prompting=TRUE;
    guint camera=eligible & (LILT_GRANT_BLUE|LILT_GRANT_BLACK);
    GtkWidget *dialog=gtk_dialog_new_with_buttons("Virtual input for this tab",parent,
        GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,"Cancel",GTK_RESPONSE_CANCEL,
        "Allow for this page",GTK_RESPONSE_ACCEPT,NULL);
    g_object_ref_sink(dialog);
    GtkDialog *d=GTK_DIALOG(dialog);
    gtk_dialog_set_default_response(d,GTK_RESPONSE_CANCEL);
    gtk_dialog_set_response_sensitive(d,GTK_RESPONSE_ACCEPT,FALSE);
    GtkWidget *box=gtk_dialog_get_content_area(d);
    gtk_container_set_border_width(GTK_CONTAINER(box),16);
    gtk_box_set_spacing(GTK_BOX(box),10);
    line(box,"Choose what this local page can use.");
    GtkWidget *address=line(box,url);
    gtk_label_set_selectable(GTK_LABEL(address),TRUE);
    gtk_label_set_lines(GTK_LABEL(address),3);
    gtk_label_set_ellipsize(GTK_LABEL(address),PANGO_ELLIPSIZE_MIDDLE);
    gtk_widget_set_tooltip_text(address,url);
    GtkWidget *cam=gtk_check_button_new_with_label(
        camera==LILT_GRANT_BLUE ? "Camera · Blue" : "Camera · Black");
    GtkWidget *mic=gtk_check_button_new_with_label("Microphone · Silence");
    gtk_box_pack_start(GTK_BOX(box),cam,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(box),mic,FALSE,FALSE,0);
    Choices choices={d,GTK_TOGGLE_BUTTON(cam),GTK_TOGGLE_BUTTON(mic)};
    g_signal_connect(cam,"toggled",G_CALLBACK(choice_changed),&choices);
    g_signal_connect(mic,"toggled",G_CALLBACK(choice_changed),&choices);
    line(box,"Only generated color and silence. No camera, microphone or file is read. "
             "Access ends on reload, navigation or a change to virtual inputs.");
    gtk_widget_show_all(dialog);
    gtk_widget_grab_focus(gtk_dialog_get_widget_for_response(d,GTK_RESPONSE_CANCEL));
    gint response=gtk_dialog_run(d);
    if (response==GTK_RESPONSE_ACCEPT && picked.revision==epoch &&
        gtk_widget_get_visible(dialog) && !gtk_widget_in_destruction(dialog)) {
        if (gtk_toggle_button_get_active(choices.camera)) picked.flags|=camera;
        if (gtk_toggle_button_get_active(choices.mic)) picked.flags|=LILT_GRANT_SILENCE;
        if (picked.flags && !(picked.flags & ~eligible)) *out=picked;
    }
    gtk_widget_destroy(dialog);
    g_object_unref(dialog);
    prompting=FALSE;
    return out->flags;
}
