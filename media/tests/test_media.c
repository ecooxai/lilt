#define _POSIX_C_SOURCE 200809L
#include "../media.c"
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>

static const char clip[] = "YUV4MPEG2 W2 H2 F2:1 Ip C420jpeg\n"
    "FRAME\n\x10\x10\x10\x10\x80\x80"
    "FRAME\n\xeb\xeb\xeb\xeb\x80\x80";
static const unsigned char wave[] = {
    'R','I','F','F',44,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
    1,0,2,0,0x80,0xbb,0,0,0,0xee,2,0,4,0,16,0,'d','a','t','a',8,0,0,0,
    0,0x40,0,0x40,0,0x80,0,0x80
};
static char *folder, *video, *audio, *bad;
static guint8 rgb[LILT_RGB_BYTES];

static void write_fixture(const char *path, const void *data, gsize n) {
    g_assert_true(g_file_set_contents(path, data, n, NULL));
}
static void test_solid(void) {
    LiltTrack v = {0};
    memset(rgb,255,sizeof rgb);
    g_assert_false(lilt_video_read(&v, 0, rgb));
    for (guint i=0; i<sizeof rgb; ++i) g_assert_cmpuint(rgb[i], ==, 0);
    lilt_track_set(&v,LILT_BLUE);
    g_assert_true(lilt_video_read(&v,G_MAXUINT64,rgb));
    for (guint i=0; i<sizeof rgb; ++i) g_assert_cmpuint(rgb[i], ==, i%3 == 2 ? 255 : 0);
    lilt_track_set(&v,LILT_DARK);
    g_assert_true(lilt_video_read(&v,5,rgb));
    for (guint i=0; i<sizeof rgb; ++i) g_assert_cmpuint(rgb[i], ==, 0);
    lilt_track_clear(&v);
}
static void test_zero(void) {
    LiltTrack a = {0};
    gint16 samples[513];
    memset(samples,255,sizeof samples);
    g_assert_false(lilt_audio_read(&a,0,samples,513));
    for (unsigned i=0; i<513; i++) g_assert_cmpint(samples[i], ==, 0);
    lilt_track_set(&a,LILT_SILENT);
    g_assert_cmpuint(a.rate, ==, 48000);
    memset(samples,255,sizeof samples);
    g_assert_true(lilt_audio_read(&a,0,samples,513));
    for (unsigned i=0; i<513; i++) g_assert_cmpint(samples[i], ==, 0);
}
static void test_wav(void) {
    LiltTrack a = {0};
    g_assert_true(lilt_track_file(&a,LILT_WAV,audio,NULL));
    g_assert_cmpuint(a.rate, ==, 48000);
    g_assert_cmpuint(a.channels, ==, 2);
    gint16 buf[11];
    g_assert_true(lilt_audio_read(&a, G_MAXUINT64, buf, 11));
    for (guint i=0;i<11;i++) g_assert_cmpint(buf[i], ==, i%2 ? 16384 : -32768);
    lilt_track_clear(&a);
    g_assert_null(a.name);
    g_assert_null(a.clip);
}
static void test_video(void) {
    LiltTrack v = {0};
    g_assert_true(lilt_track_file(&v,LILT_Y4M,video,NULL));
    g_assert_cmpuint(v.count, ==, 2);
    for (guint i=0;i<8;i++) {
        g_assert_true(lilt_video_read(&v, (guint64)i*500000 + 499999,rgb));
        g_assert_cmpuint(rgb[0], ==, 0);
        g_assert_cmpuint(rgb[LILT_RGB_BYTES/2+3*160], ==, i % 2 ? 255 : 0);
    }
    lilt_track_clear(&v);
}
static void test_truncation(void) {
    LiltTrack track = {0};
    lilt_track_set(&track,LILT_BLUE);
    for (gsize n=0;n<sizeof wave;n++) {
        write_fixture(bad,wave,n);
        g_assert_false(lilt_track_file(&track,LILT_WAV,bad,NULL));
    }
    for (gsize n=0;n<sizeof clip-1;n++) {
        if (n==sizeof clip-1-12) continue; /* A complete single frame. */
        write_fixture(bad,clip,n);
        g_assert_false(lilt_track_file(&track,LILT_Y4M,bad,NULL));
    }
    g_assert_cmpint(track.kind, ==, LILT_BLUE);
}
static void test_bad_headers(void) {
    LiltTrack t = {0};
    const char *bad_clip[] = {
        "YUV4MPEG2 W0 H4 F1:1 C420\nFRAME\n.......",
        "YUV4MPEG2 W2 H2 F1:0 C420\nFRAME\n.......",
        "YUV4MPEG2 W2 H2 F600:1 C420\nFRAME\n.......",
        "YUV4MPEG2 W4294967295 H4 F1:1 C420\nFRAME\n.......",
        "YUV4MPEG2 W2 H2 F2:1 C420p10\nFRAME\n.......",
        "YUV4MPEG2 W2 H2 F2:1 C444\nFRAME\n.......",
        "YUV4MPEG2 W3 H2 F2:1 C420\nFRAME\n......."};
    for (gsize i=0;i<G_N_ELEMENTS(bad_clip);++i) {
        write_fixture(bad,bad_clip[i],strlen(bad_clip[i]));
        g_assert_false(lilt_track_file(&t,LILT_Y4M,bad,NULL));
    }
    guint8 buf[sizeof wave];
    for (gsize i=0;i<44;i++) {
        memcpy(buf,wave,sizeof wave);
        buf[i]^=0x80;
        write_fixture(bad,buf,sizeof buf);
        g_assert_false(lilt_track_file(&t,LILT_WAV,bad,NULL));
    }
    g_assert_null(t.clip);
}
static void test_locality(void) {
    LiltTrack t = {0};
    g_assert_false(lilt_track_file(&t,LILT_Y4M,"https://invalid.example/clip.y4m",NULL));
    g_assert_false(lilt_track_file(&t,LILT_Y4M,"clip.y4m",NULL));
    g_assert_false(lilt_track_file(&t,LILT_WAV,folder,NULL));
    unlink(bad);
    g_assert_cmpint(symlink(video,bad),==,0);
    g_assert_false(lilt_track_file(&t,LILT_Y4M,bad,NULL));
    unlink(bad);
    g_assert_cmpint(mkfifo(bad,0600),==,0);
    g_assert_false(lilt_track_file(&t,LILT_WAV,bad,NULL));
    unlink(bad);
}
static void spin(gint64 ms) {
    gint64 until = g_get_monotonic_time() + ms * 1000;
    do {
        while (g_main_context_iteration(NULL,FALSE)) {}
        g_usleep(1000);
    } while (g_get_monotonic_time() < until);
}
static void process(Studio *s,LiltKind kind, const char *path) {
    load_path(s,kind,g_strdup(path));
    for (int i=0;i<200 && !gtk_widget_get_sensitive(s->controls);i++) spin(5);
    g_assert_true(gtk_widget_get_sensitive(s->controls));
}
static void test_dialog(void) {
    Studio *s = &studio;
    lilt_media_show(NULL);
    spin(70);
    GtkWidget *first = s->dialog;
    lilt_media_show(NULL);
    g_assert_true(first==s->dialog);
    g_assert_false(s->enabled);
    g_assert_false(gtk_widget_get_sensitive(s->controls));
    gtk_switch_set_active(GTK_SWITCH(s->switcher), TRUE);
    spin(200);
    g_assert_cmpint(s->video.kind,==,LILT_BLUE);
    g_assert_cmpint(s->audio.kind,==,LILT_SILENT);
    g_assert_cmpuint(s->timer,==,0);
    GdkWindow *win = gtk_widget_get_window(first);
    GdkPixbuf *shot = gdk_pixbuf_get_from_window(win,0,0,gdk_window_get_width(win),
                                               gdk_window_get_height(win));
    const char *path=g_getenv("LILT_TEST_SCREENSHOT");
    if (path) g_assert_true(gdk_pixbuf_save(shot,path,"png",NULL,NULL));
    g_object_unref(shot);
    gtk_combo_box_set_active(GTK_COMBO_BOX(s->camera),1);
    g_assert_cmpint(s->video.kind,==,LILT_DARK);
    process(s,LILT_Y4M,video);
    process(s,LILT_WAV,audio);
    g_assert_cmpint(s->audio.kind,==,LILT_WAV);
    g_assert_cmpint(s->video.kind,==,LILT_Y4M);
    g_assert_cmpuint(s->timer,>,0);
    guint pos=LILT_RGB_BYTES/2+3*160;
    int px = 0, py = 0;
    g_assert_true(gtk_widget_translate_coordinates(s->preview, first,
        gtk_widget_get_allocated_width(s->preview)/2,
        gtk_widget_get_allocated_height(s->preview)/2, &px, &py));
    gboolean dark_pixel=FALSE,light_pixel=FALSE;
    gboolean black=FALSE,white=FALSE;
    for (guint i=0;i<30;i++) {
        spin(40);
        guint8 x=gdk_pixbuf_get_pixels(s->frame)[pos];
        black |= x==0; white |= x==255;
        GdkPixbuf *pixel=gdk_pixbuf_get_from_window(win,px,py,1,1);
        g_assert_nonnull(pixel);
        guint8 rendered = *gdk_pixbuf_get_pixels(pixel);
        dark_pixel |= rendered == 0; light_pixel |= rendered == 255;
        g_object_unref(pixel);
    }
    g_assert_true(black && white);
    g_assert_true(dark_pixel && light_pixel);
    g_assert_cmpfloat(gtk_level_bar_get_value(GTK_LEVEL_BAR(s->meter)),==,1.0);
    gtk_dialog_response(GTK_DIALOG(first),GTK_RESPONSE_CLOSE);
    g_assert_null(s->dialog);
    g_assert_cmpuint(s->timer,==,0);
    lilt_media_show(NULL);
    g_assert_cmpint(s->video.kind,==,LILT_Y4M);
    g_assert_cmpint(s->audio.kind,==,LILT_WAV);
    gtk_combo_box_set_active(GTK_COMBO_BOX(s->mic),0);
    g_assert_null(s->audio.clip);
    gtk_combo_box_set_active(GTK_COMBO_BOX(s->camera),0);
    g_assert_null(s->video.clip);
    g_assert_cmpuint(s->timer,==,0);
    load_path(s,LILT_WAV,g_strdup(audio));
    gtk_switch_set_active(GTK_SWITCH(s->switcher),FALSE);
    spin(120);
    g_assert_false(s->enabled);
    g_assert_null(s->audio.clip);
    g_assert_null(s->video.clip);
    gtk_widget_destroy(s->dialog);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    folder=g_dir_make_tmp("lilt-media-XXXXXX",NULL);
    g_assert_nonnull(folder);
    video=g_build_filename(folder,"test.y4m",NULL);
    audio=g_build_filename(folder,"test.wav",NULL);
    bad=g_build_filename(folder,"bad",NULL);
    write_fixture(video,clip,sizeof clip-1);
    write_fixture(audio,wave,sizeof wave);
    g_test_add_func("/track/solid",test_solid);
    g_test_add_func("/track/zero",test_zero);
    g_test_add_func("/track/wav",test_wav);
    g_test_add_func("/track/video",test_video);
    g_test_add_func("/track/truncated",test_truncation);
    g_test_add_func("/track/malformed",test_bad_headers);
    g_test_add_func("/track/locality",test_locality);
    if (!g_getenv("LILT_CORE_ONLY")) {
        gtk_init(&argc,&argv);
        g_test_add_func("/widget/preview",test_dialog);
    }
    int status=g_test_run();
    unlink(audio);unlink(video);unlink(bad);rmdir(folder);
    g_free(folder);g_free(audio);g_free(video);g_free(bad);
    return status;
}
