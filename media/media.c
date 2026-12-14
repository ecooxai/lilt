#include "media.h"
#include "clip.h"
#include "grant_internal.h"

/* Private, application-lifetime state. No web content can mutate these fields.
 * A worker decodes picked files; all GTK and track access stays on the UI thread. */
typedef struct {
    GtkWidget *dialog, *switcher, *controls, *preview, *meter, *status, *camera, *mic;
    guint timer, generation;
    GCancellable *pending;
    gboolean enabled;
    LiltTrack video, audio;
    GdkPixbuf *frame;
    gint64 start;
} Studio;

static Studio studio;
typedef struct {
    guint generation;
    char *path;
    LiltTrack track;
    LiltKind kind;
} Pick;

static void release_pick(gpointer data) {
    Pick *job = data;
    lilt_track_clear(&job->track);
    g_free(job->path);
    g_free(job);
}

static void decode(GTask *task, gpointer object, gpointer data, GCancellable *cancel) {
    (void)object;
    /* Only one decoder can allocate a clip, even during rapid cancel/reopen. */
    static GMutex serial;
    Pick *job = data;
    GError *error = NULL;
    g_mutex_lock(&serial);
    gboolean ok = lilt_track_load(&job->track, job->kind, job->path, cancel, &error);
    g_mutex_unlock(&serial);
    if (!ok)
        g_task_return_error(task, error);
    else
        g_task_return_boolean(task, TRUE);
}

/* Render directly from the current pixels; GtkImage can cache the surface. */
static gboolean draw_frame(GtkWidget *view, cairo_t *cr, gpointer data) {
    (void)view;
    Studio *s = data;
    if (!s->frame) return FALSE;
    gdk_cairo_set_source_pixbuf(cr, s->frame, 0, 0);
    cairo_paint(cr);
    return TRUE;
}

static gboolean preview(gpointer data) {
    Studio *s = data;
    if (!gtk_widget_get_mapped(s->dialog)) return G_SOURCE_CONTINUE;
    guint64 elapsed = g_get_monotonic_time() - s->start;
    if (s->video.kind == LILT_Y4M) {
        lilt_video_read(&s->video, elapsed, gdk_pixbuf_get_pixels(s->frame));
        gtk_widget_queue_draw(s->preview);
    }
    if (s->audio.kind == LILT_WAV) {
        gint16 buf[4800];
        guint count = s->audio.rate / 20;
        guint64 pos = elapsed / G_USEC_PER_SEC * s->audio.rate +
                      elapsed % G_USEC_PER_SEC * s->audio.rate / G_USEC_PER_SEC;
        lilt_audio_read(&s->audio, pos, buf, count);
        int peak = 0;
        for (guint i = 0; i < count; i++) peak = MAX(peak, ABS((int)buf[i]));
        gtk_level_bar_set_value(GTK_LEVEL_BAR(s->meter), peak / 32768.0);
    }
    return G_SOURCE_CONTINUE;
}

static void stop_timer(Studio *s) {
    if (s->timer) { g_source_remove(s->timer); s->timer = 0; }
}

static void publish_availability(const Studio *s) {
    guint mask=0;
    if (s->enabled && !s->pending && !s->video.clip && !s->audio.clip &&
        s->audio.kind==LILT_SILENT) {
        if (s->video.kind==LILT_BLUE) mask=LILT_GRANT_BLUE|LILT_GRANT_SILENCE;
        if (s->video.kind==LILT_DARK) mask=LILT_GRANT_BLACK|LILT_GRANT_SILENCE;
    }
    lilt_grant_studio_update(mask);
}

static void refresh(Studio *s) {
    stop_timer(s);
    s->start = g_get_monotonic_time();
    gtk_widget_set_sensitive(s->controls, s->enabled);
    gboolean has_video = s->video.kind == LILT_Y4M;
    gboolean has_audio = s->audio.kind == LILT_WAV;
    gtk_combo_box_set_active(GTK_COMBO_BOX(s->camera),
                             has_video ? 2 : (s->video.kind == LILT_DARK ? 1 : 0));
    gtk_combo_box_set_active(GTK_COMBO_BOX(s->mic), has_audio ? 1 : 0);
    lilt_video_read(&s->video, 0, gdk_pixbuf_get_pixels(s->frame));
    gtk_widget_queue_draw(s->preview);
    gtk_level_bar_set_value(GTK_LEVEL_BAR(s->meter), 0);
    if (has_video || has_audio) s->timer = g_timeout_add(50, preview, s);
    gtk_label_set_text(GTK_LABEL(s->status), !s->enabled ?
        "Off. No virtual input is active." :
        (has_video || has_audio) ?
        "File preview stays private. Compressed clips loop up to 8 seconds. Page access is off." :
        "Virtual input is ready. A local page needs separate permission in Settings.");
    publish_availability(s);
}

static void finished(GObject *source, GAsyncResult *result, gpointer data) {
    (void)source;
    Studio *s = data;
    GTask *task = G_TASK(result);
    Pick *job = g_task_get_task_data(task);
    GError *err = NULL;
    gboolean ok = g_task_propagate_boolean(task, &err);
    if (s->dialog && s->generation == job->generation && s->enabled) {
        g_clear_object(&s->pending);
        if (ok) {
            gboolean cam = job->kind == LILT_Y4M;
            LiltTrack *dest = cam ? &s->video : &s->audio;
            lilt_track_clear(dest);
            *dest = job->track;
            job->track = (LiltTrack){0};
            GtkComboBoxText *combo = GTK_COMBO_BOX_TEXT(cam ? s->camera : s->mic);
            int index = cam ? 2 : 1;
            if (gtk_combo_box_get_active(GTK_COMBO_BOX(combo)) == index)
                gtk_combo_box_text_remove(combo, index);
            gtk_combo_box_text_insert_text(combo, index, dest->name);
        }
        refresh(s);
        if (err) gtk_label_set_text(GTK_LABEL(s->status), err->message);
    }
    g_clear_error(&err);
}

static void cancel_load(Studio *s) {
    s->generation++;
    if (s->pending) g_cancellable_cancel(s->pending);
    g_clear_object(&s->pending);
}

static void load_path(Studio *s, LiltKind kind, char *path) {
    cancel_load(s);
    s->pending = g_cancellable_new();
    Pick *job = g_new0(Pick, 1);
    job->path = path;
    job->kind = kind;
    job->generation = s->generation;
    gtk_widget_set_sensitive(s->controls, FALSE);
    gtk_label_set_text(GTK_LABEL(s->status), "Preparing your preview…");
    GTask *task = g_task_new(NULL, s->pending, finished, s);
    g_task_set_task_data(task, job, release_pick);
    g_task_run_in_thread(task, decode);
    g_object_unref(task);
    publish_availability(s);
}

static void chosen(GtkDialog *dialog, gint id, gpointer data) {
    Studio *s = &studio;
    if (id == GTK_RESPONSE_ACCEPT && s->dialog && s->enabled) {
        gchar *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        if (path) load_path(s, GPOINTER_TO_INT(data), path);
    }
    gtk_widget_destroy(GTK_WIDGET(dialog));
}

static void pick_file(GtkButton *button, gpointer data) {
    (void)button;
    gboolean cam = GPOINTER_TO_INT(data) == LILT_Y4M;
    GtkWidget *dlg = gtk_file_chooser_dialog_new(
        cam ? "Choose a camera clip" : "Choose microphone audio",
        GTK_WINDOW(studio.dialog), GTK_FILE_CHOOSER_ACTION_OPEN, "_Cancel",
        GTK_RESPONSE_CANCEL, "_Select", GTK_RESPONSE_ACCEPT, NULL);
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dlg), TRUE);
    gtk_file_chooser_set_local_only(GTK_FILE_CHOOSER(dlg), TRUE);
    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, cam ? "MP4 · WebM · Y4M" :
                             "MP3 · Ogg · FLAC · WAV · M4A · MP4 · WebM");
    gtk_file_filter_add_pattern(filter, "*.[mM][pP]4");
    gtk_file_filter_add_pattern(filter, "*.[wW][eE][bB][mM]");
    if (cam) {
        gtk_file_filter_add_pattern(filter, "*.[yY]4[mM]");
    } else {
        gtk_file_filter_add_pattern(filter, "*.[wW][aA][vV]");
        gtk_file_filter_add_pattern(filter, "*.[mM][pP]3");
        gtk_file_filter_add_pattern(filter, "*.[oO][gG][gG]");
        gtk_file_filter_add_pattern(filter, "*.[oO][pP][uU][sS]");
        gtk_file_filter_add_pattern(filter, "*.[fF][lL][aA][cC]");
        gtk_file_filter_add_pattern(filter, "*.[mM]4[aA]");
    }
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dlg), filter);
    g_signal_connect(dlg, "response", G_CALLBACK(chosen), data);
    gtk_widget_show(dlg);
}

static void changed(GtkComboBox *combo, gpointer data) {
    Studio *s = data;
    int index = gtk_combo_box_get_active(combo);
    gboolean cam = GTK_WIDGET(combo) == s->camera;
    int file_index = cam ? 2 : 1;
    if (!s->enabled || index < 0 || index >= file_index) return;
    LiltTrack *t = cam ? &s->video : &s->audio;
    LiltKind kind = cam ? (index == 0 ? LILT_BLUE : LILT_DARK) : LILT_SILENT;
    if (kind == t->kind) return;
    gboolean had_file = t->clip != NULL;
    lilt_track_set(t, kind);
    if (had_file) gtk_combo_box_text_remove(GTK_COMBO_BOX_TEXT(combo), file_index);
    refresh(s);
}

static void toggle(GObject *obj, GParamSpec *ps, gpointer data) {
    (void)ps;
    Studio *s = data;
    cancel_load(s);
    s->enabled = gtk_switch_get_active(GTK_SWITCH(obj));
    if (s->enabled) {
        lilt_track_set(&s->video, LILT_BLUE);
        lilt_track_set(&s->audio, LILT_SILENT);
    } else {
        if (s->video.clip) gtk_combo_box_text_remove(GTK_COMBO_BOX_TEXT(s->camera), 2);
        if (s->audio.clip) gtk_combo_box_text_remove(GTK_COMBO_BOX_TEXT(s->mic), 1);
        lilt_track_clear(&s->video);
        lilt_track_clear(&s->audio);
    }
    refresh(s);
}

static void close_studio(GtkWidget *dialog, gpointer data) {
    (void)dialog;
    Studio *s = data;
    cancel_load(s);
    stop_timer(s);
    g_clear_object(&s->frame);
    s->dialog = NULL;
    publish_availability(s);
}

static GtkWidget *row(GtkWidget *box, const char *caption, LiltKind kind,
                      const LiltTrack *track) {
    GtkWidget *line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *combo = gtk_combo_box_text_new();
    gboolean cam = kind == LILT_Y4M;
    GtkWidget *label = gtk_label_new(caption);
    gtk_widget_set_size_request(label, 92, -1);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
    gtk_box_pack_start(GTK_BOX(line), label, FALSE, FALSE, 0);
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), cam ? "Pure blue" : "Silence");
    if (cam) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), "Dark");
    if (track->name) gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(combo), track->name);
    GList *cells = gtk_cell_layout_get_cells(GTK_CELL_LAYOUT(combo));
    for (GList *it = cells; it; it = it->next)
        if (GTK_IS_CELL_RENDERER_TEXT(it->data))
            g_object_set(it->data, "ellipsize", PANGO_ELLIPSIZE_MIDDLE,
                         "max-width-chars", 20, NULL);
    g_list_free(cells);
    gtk_widget_set_size_request(combo, 128, -1);
    g_signal_connect(combo, "changed", G_CALLBACK(changed), &studio);
    gtk_box_pack_start(GTK_BOX(line), combo, TRUE, TRUE, 0);
    GtkWidget *open = gtk_button_new_with_label(cam ? "Open video…" : "Open audio…");
    gtk_widget_set_tooltip_text(open, cam ?
        "MP4/WebM: loop up to 8 s (16 MiB). Y4M: up to 135 frames." :
        "MP3, Ogg, FLAC, M4A, MP4 or WebM: loop up to 8 s (16 MiB). Also PCM16 WAV.");
    g_signal_connect(open, "clicked", G_CALLBACK(pick_file), GINT_TO_POINTER(kind));
    gtk_box_pack_start(GTK_BOX(line), open, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), line, FALSE, FALSE, 0);
    return combo;
}

void lilt_media_show(GtkWindow *parent) {
    Studio *s = &studio;
    if (s->dialog) { gtk_window_present(GTK_WINDOW(s->dialog)); return; }
    s->dialog = gtk_dialog_new_with_buttons("Virtual inputs", parent,
        GTK_DIALOG_DESTROY_WITH_PARENT, "_Done", GTK_RESPONSE_CLOSE, NULL);
    gtk_window_set_resizable(GTK_WINDOW(s->dialog), FALSE);
    g_signal_connect_swapped(s->dialog, "response", G_CALLBACK(gtk_widget_destroy), s->dialog);
    g_signal_connect(s->dialog, "destroy", G_CALLBACK(close_studio), s);
    GtkWidget *box = gtk_dialog_get_content_area(GTK_DIALOG(s->dialog));
    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_set_spacing(GTK_BOX(box), 14);
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget *title = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(title), "<b>Use virtual inputs</b>");
    gtk_box_pack_start(GTK_BOX(head), title, FALSE, FALSE, 0);
    s->switcher = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(s->switcher), s->enabled);
    g_signal_connect(s->switcher, "notify::active", G_CALLBACK(toggle), s);
    gtk_box_pack_end(GTK_BOX(head), s->switcher, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), head, FALSE, FALSE, 0);
    s->controls = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_box_pack_start(GTK_BOX(box), s->controls, FALSE, FALSE, 0);
    s->camera = row(s->controls, "Camera", LILT_Y4M, &s->video);
    s->frame = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, LILT_VIDEO_WIDTH, LILT_VIDEO_HEIGHT);
    s->preview = gtk_drawing_area_new();
    gtk_widget_set_size_request(s->preview, LILT_VIDEO_WIDTH, LILT_VIDEO_HEIGHT);
    gtk_widget_set_halign(s->preview, GTK_ALIGN_CENTER);
    g_signal_connect(s->preview, "draw", G_CALLBACK(draw_frame), s);
    gtk_box_pack_start(GTK_BOX(s->controls), s->preview, FALSE, FALSE, 0);
    s->mic = row(s->controls, "Microphone", LILT_WAV, &s->audio);
    s->meter = gtk_level_bar_new();
    gtk_box_pack_start(GTK_BOX(s->controls), s->meter, FALSE, FALSE, 0);
    s->status = gtk_label_new(NULL);
    gtk_label_set_max_width_chars(GTK_LABEL(s->status), 45);
    gtk_label_set_line_wrap(GTK_LABEL(s->status), TRUE);
    gtk_label_set_xalign(GTK_LABEL(s->status), 0);
    gtk_box_pack_start(GTK_BOX(box),s->status,FALSE,FALSE,0);
    GtkWidget *note = gtk_label_new("Real camera, microphone and screen capture unavailable.");
    gtk_style_context_add_class(gtk_widget_get_style_context(note), "dim-label");
    gtk_label_set_xalign(GTK_LABEL(note), 0);
    gtk_box_pack_start(GTK_BOX(box),note,FALSE,FALSE,0);
    refresh(s);
    gtk_widget_show_all(s->dialog);
}
