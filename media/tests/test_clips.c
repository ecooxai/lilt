#define _POSIX_C_SOURCE 200809L
#include "../media.c"
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

static gchar *folder;
static guint8 pixels[LILT_RGB_BYTES];
static const guint middle = (90 * 320 + 160) * 3;

static char *fixture(const char *name) {
    return g_build_filename(folder, name, NULL);
}

static void read_fixture(LiltTrack *t, LiltKind kind, const char *name) {
    char *file = fixture(name);
    GError *error = NULL;
    gboolean ok = lilt_track_file(t, kind, file, &error);
    if (error) g_test_message("%s: %s", name, error->message);
    g_assert_no_error(error);
    g_assert_true(ok);
    g_assert_cmpstr(t->name, ==, name);
    g_free(file);
}

static void test_colors(void) {
    const char *files[] = {"colors.mp4", "colors.webm"};
    LiltTrack t = {0};
    for (gsize i=0; i<G_N_ELEMENTS(files); ++i) {
        read_fixture(&t, LILT_Y4M, files[i]);
        g_assert_cmpuint(t.count, >=, 14);
        g_assert_cmpuint(t.count, <=, 16);
        g_assert_cmpuint(t.fps_num, ==, 15);
        g_assert_cmpuint(g_bytes_get_size(t.clip), ==, t.count * LILT_RGB_BYTES);
        g_assert_true(lilt_video_read(&t, 110000, pixels));
        g_assert_cmpuint(pixels[middle], >, 205);
        g_assert_cmpuint(pixels[middle+2], <, 40);
        g_assert_true(lilt_video_read(&t, 800000, pixels));
        g_assert_cmpuint(pixels[middle], <, 40);
        g_assert_cmpuint(pixels[middle+2], >, 205);
        guint64 wrap = t.count * G_USEC_PER_SEC / t.fps_num;
        g_assert_true(lilt_video_read(&t, wrap + 110000, pixels));
        g_assert_cmpuint(pixels[middle], >, 205);
        g_test_message("%s: %u moving RGB frames, verified both colors and wrap",files[i],t.count);
    }
    lilt_track_clear(&t);
}

static int peak(LiltTrack *t, guint start) {
    gint16 buf[2400];
    g_assert_true(lilt_audio_read(t, start, buf, G_N_ELEMENTS(buf)));
    int p = 0;
    for (gsize i = 0; i < G_N_ELEMENTS(buf); ++i) p = MAX(p, ABS((int)buf[i]));
    return p;
}
static void test_samples(void) {
    const char *files[] = {"tone.mp3","tone.ogg","tone.flac","tone.m4a",
                           "colors.mp4","colors.webm"};
    LiltTrack t = {0};
    for (gsize i = 0; i < G_N_ELEMENTS(files); ++i) {
        read_fixture(&t, LILT_WAV, files[i]);
        g_assert_cmpuint(t.rate, ==, 48000);
        g_assert_cmpuint(t.channels, ==, 1);
        g_assert_cmpuint(t.count, >, 45000);
        g_assert_cmpuint(t.count, <, 52000);
        int loud = peak(&t, 5000), quiet = peak(&t, 35000);
        g_assert_cmpint(loud, >, 1500);
        g_assert_cmpint(quiet, <, 100);
        g_assert_cmpint(peak(&t, t.count + 5000), ==, loud);
        g_test_message("%s: %u mono samples; peaks %d/%d", files[i],t.count,loud,quiet);
    }
    lilt_track_clear(&t);
}

static void test_caps(void) {
    LiltTrack t = {0};
    read_fixture(&t, LILT_Y4M, "long.mp4");
    g_assert_cmpuint(t.count, ==, 120);
    g_assert_true(lilt_video_read(&t, 6000000, pixels));
    g_assert_cmpuint(pixels[middle], >, 200);
    g_assert_cmpuint(pixels[middle+1], >, 200);
    g_assert_cmpuint(pixels[middle+2], >, 200);
    g_assert_cmpuint(pixels[3], <, 15);  /* black side bars for square video */
    read_fixture(&t, LILT_WAV, "long.flac");
    g_assert_cmpuint(t.count, ==, 8 * 48000);
    lilt_track_clear(&t);
}

static void refuse(LiltTrack *t, LiltKind kind, const char *name) {
    char *file = fixture(name);
    GError *err = NULL;
    g_assert_false(lilt_track_file(t,kind,file,&err));
    g_assert_nonnull(err);
    g_assert_cmpint(t->kind, ==, LILT_DARK);
    g_assert_null(t->clip);
    g_clear_error(&err);
    g_free(file);
}
static void test_reject(void) {
    LiltTrack t = {0};
    lilt_track_set(&t,LILT_DARK);
    char *file = fixture("invalid.mp4");
    g_assert_true(g_file_set_contents(file, "#EXTM3U\n#EXTINF:2,\nnot-a-clip.mp4\n", -1,NULL));
    refuse(&t,LILT_Y4M,"invalid.mp4");  /* no matching demuxer */
    g_assert_true(g_file_set_contents(file, "1234ftypmp42junk...", -1,NULL));
    refuse(&t,LILT_Y4M,"invalid.mp4");  /* container parsing error */
    g_assert_cmpint(truncate(file,16*1024*1024+1), ==, 0);
    refuse(&t,LILT_Y4M,"invalid.mp4");
    unlink(file);
    g_free(file);
    refuse(&t,LILT_WAV,"long.mp4");  /* no audio */
    refuse(&t,LILT_Y4M,"tone.flac");
    GCancellable *cancel = g_cancellable_new();
    g_cancellable_cancel(cancel);
    file = fixture("colors.mp4");
    GError *error = NULL;
    g_assert_false(lilt_track_load(&t,LILT_Y4M,file,cancel,&error));
    g_assert_error(error,G_IO_ERROR,G_IO_ERROR_CANCELLED);
    g_assert_cmpint(t.kind, ==, LILT_DARK);
    g_clear_error(&error);
    g_free(file);
    g_object_unref(cancel);
    lilt_track_clear(&t);
}

static void spin(guint ms) {
    gint64 until = g_get_monotonic_time()+ms*1000;
    do {
        while (g_main_context_iteration(NULL, FALSE)) {}
        g_usleep(1000);
    } while (g_get_monotonic_time() < until);
}
static void pick(Studio *s, LiltKind kind, const char *name) {
    load_path(s,kind,fixture(name));
    g_assert_false(gtk_widget_get_sensitive(s->controls));
    for (int i=0;i<2000 && s->pending;++i) spin(5);
    g_assert_null(s->pending);
    g_assert_true(gtk_widget_get_sensitive(s->controls));
}
static void test_studio(void) {
    Studio *s = &studio;
    lilt_media_show(NULL);
    gtk_switch_set_active(GTK_SWITCH(s->switcher), TRUE);
    pick(s,LILT_Y4M,"colors.mp4");
    pick(s,LILT_WAV,"tone.ogg");
    g_assert_cmpstr(s->video.name, ==, "colors.mp4");
    g_assert_cmpstr(s->audio.name, ==, "tone.ogg");
    gboolean red = FALSE, blue = FALSE, loud = FALSE, quiet = FALSE;
    int x=0, y=0;
    g_assert_true(gtk_widget_translate_coordinates(s->preview,s->dialog,160,90,&x,&y));
    GdkWindow *window = gtk_widget_get_window(s->dialog);
    for (int i=0;i<36;++i) {
        spin(35);
        GdkPixbuf *px = gdk_pixbuf_get_from_window(window,x,y,1,1);
        g_assert_nonnull(px);
        const guint8 *buf = gdk_pixbuf_get_pixels(px);
        red |= buf[0] > 205 && buf[2] < 40;
        blue |= buf[2] > 205 && buf[0] < 40;
        g_object_unref(px);
        double level = gtk_level_bar_get_value(GTK_LEVEL_BAR(s->meter));
        loud |= level > 0.04;
        quiet |= level < 0.01;
    }
    g_assert_true(red && blue && loud && quiet);
    pick(s,LILT_Y4M,"colors.webm");
    pick(s,LILT_WAV,"long.mp4");
    g_assert_cmpstr(s->video.name, ==, "colors.webm");
    g_assert_cmpstr(s->audio.name, ==, "tone.ogg");
    g_assert_nonnull(strstr(gtk_label_get_text(GTK_LABEL(s->status)),"audio"));
    load_path(s,LILT_Y4M,fixture("long.mp4"));
    spin(5);
    gtk_switch_set_active(GTK_SWITCH(s->switcher),FALSE);
    spin(300);
    g_assert_false(s->enabled);
    g_assert_null(s->video.clip);
    g_assert_null(s->audio.clip);
    g_assert_null(s->pending);
    g_assert_cmpuint(s->timer,==,0);
    gtk_widget_destroy(s->dialog);
}
int main(int argc, char **argv) {
    g_test_init(&argc,&argv,NULL);
    folder = g_strdup(g_getenv("LILT_CLIP_FIXTURES"));
    g_assert_nonnull(folder);
    g_test_add_func("/clips/colors",test_colors);
    g_test_add_func("/clips/samples",test_samples);
    g_test_add_func("/clips/caps",test_caps);
    g_test_add_func("/clips/reject",test_reject);
    if (!g_getenv("LILT_CORE_ONLY")) {
        gtk_init(&argc,&argv);
        g_test_add_func("/clips/widget",test_studio);
    }
    int status = g_test_run();
    g_free(folder);
    return status;
}
