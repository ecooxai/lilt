/* This translation unit must never be compiled or run against a hardware driver. */
#define LILT_REQUIRE_DUMMY 1
#include "../player.c"

static gchar *path;
static void spin(guint ms) {
    gint64 stop=g_get_monotonic_time() + (gint64)ms*1000;
    do {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    } while (g_get_monotonic_time() < stop);
}
static LocalMovie *launch(gboolean bytes) {
    GError *err=NULL;
    gboolean ok;
    if (bytes) {
        gchar *contents=NULL;
        gsize size=0;
        g_assert_true(g_file_get_contents(path,&contents,&size,&err));
        GBytes *b=g_bytes_new_take(contents,size);
        ok=lilt_player_open_bytes(NULL,b,"video/mp4",&err);
        g_bytes_unref(b);
    } else ok=lilt_player_open(NULL,path,&err);
    g_assert_no_error(err);
    g_assert_true(ok);
    LocalMovie *m=NULL;
    GList *all=gtk_window_list_toplevels();
    for (GList *l=all;l;l=l->next) {
        LocalMovie *match=g_object_get_data(G_OBJECT(l->data),"lilt-movie");
        if (match) m=match;
    }
    g_list_free(all);
    g_assert_nonnull(m);
    g_assert_nonnull(m->feed);
    g_assert_null(m->audio);
    g_assert_cmpstr(gtk_button_get_label(GTK_BUTTON(m->sound_button)),==,"Unmute");
    return m;
}
static void wait_audio(LocalMovie *m) {
    for (int i=0;i<400 && m->audio && !m->audio->ready;++i) spin(5);
    if (!m->audio) g_test_message("sound status: %s",gtk_label_get_text(GTK_LABEL(m->sound_status)));
    g_assert_nonnull(m->audio);
    g_assert_cmpstr(output.GetCurrentAudioDriver(),==,"dummy");
    g_assert_true(m->audio->ready);
}
static int peak(LocalMovie *m) {
    g_assert_nonnull(m->audio);
    g_assert_true(m->audio->ready);
    int max=0;
    for (guint i=0;i<AUDIO_BLOCK;i+=2) {
        int val=(gint16)(m->audio->pcm[i] | (m->audio->pcm[i+1]<<8));
        max=MAX(max,ABS(val));
    }
    return max;
}
static void exercise(gconstpointer data) {
    LocalMovie *m=launch(GPOINTER_TO_INT(data));
    /* Start paused. The first 41.67 ms PCM block must be audible (tone marker). */
    gtk_button_clicked(GTK_BUTTON(m->toggle));
    g_assert_true(m->paused);
    gtk_button_clicked(GTK_BUTTON(m->sound_button));
    wait_audio(m);
    g_assert_cmpuint(m->audio->blocks,==,0);
    g_assert_cmpuint(output.GetQueuedAudioSize(m->audio->device),==,0);
    int tone=peak(m);
    g_assert_cmpint(tone,>,400);
    gtk_button_clicked(GTK_BUTTON(m->toggle));
    for (int i=0;i<650 && m->frame < 27 && m->audio;++i) spin(5);
    g_assert_nonnull(m->audio);
    g_assert_cmpuint(m->frame,>=,27);
    g_assert_cmpuint(m->frame,==,m->audio->blocks);
    gtk_button_clicked(GTK_BUTTON(m->toggle));
    wait_audio(m);
    int silent=peak(m);
    g_assert_cmpint(silent,<,25);
    guint tick=m->frame;
    guint queue=output.GetQueuedAudioSize(m->audio->device);
    g_assert_cmpuint(queue,<=,3*AUDIO_BLOCK);
    spin(130);
    g_assert_cmpuint(m->frame,==,tick);
    g_assert_cmpuint(output.GetQueuedAudioSize(m->audio->device),==,queue);
    /* Seek into the second tone marker: no stale silence accepted. */
    play_from(m,5);
    gtk_button_clicked(GTK_BUTTON(m->toggle));
    wait_audio(m);
    g_assert_cmpuint(m->frame,==,5*FPS);
    int after=peak(m);
    g_assert_cmpint(after,>,400);
    g_test_message("PCM peak start=%d at 1s=%d at 5s=%d, ticks=%u queued=%u",tone,silent,after,tick,queue);
    gtk_button_clicked(GTK_BUTTON(m->toggle));
    for (int i=0;i<300 && m->frame == 5*FPS;i++) spin(5);
    g_assert_nonnull(m->audio);
    g_assert_cmpuint(m->audio->blocks,>,0);
    g_assert_cmpuint(m->frame-5*FPS,==,m->audio->blocks);
    gtk_button_clicked(GTK_BUTTON(m->sound_button));
    g_assert_null(m->audio);
    gtk_button_clicked(GTK_BUTTON(m->sound_button));
    gtk_button_clicked(GTK_BUTTON(m->stop));
    g_assert_null(m->audio);
    g_assert_null(m->feed);
    gtk_button_clicked(GTK_BUTTON(m->toggle));
    g_assert_null(m->audio);
    gtk_button_clicked(GTK_BUTTON(m->sound_button));
    gtk_widget_destroy(m->window);
    spin(125);
}
int main(int argc,char **argv) {
    g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    gtk_init(&argc,&argv);
    g_test_init(&argc,&argv,NULL);
    gchar *root=g_get_current_dir();
    path=g_build_filename(root,"build","media-player","audio-marker.mp4",NULL);
    g_free(root);
    g_test_add_data_func("/audio/local",GINT_TO_POINTER(FALSE),exercise);
    g_test_add_data_func("/audio/bytes",GINT_TO_POINTER(TRUE),exercise);
    int status=g_test_run();
    g_free(path);
    return status;
}
