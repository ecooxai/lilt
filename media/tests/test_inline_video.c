#define _POSIX_C_SOURCE 200809L
#include "../inline_video.h"
#include <gio/gio.h>
#include <stdint.h>
#include <string.h>

static LiltVideo *fixture(const char *kind) {
    char *input=g_strdup_printf("build/media-inline/fixture.%s",kind);
    gsize size=0;
    char *data=NULL;
    GError *err=NULL;
    g_assert_true(g_file_get_contents(input,&data,&size,&err));
    g_assert_no_error(err);
    GBytes *b=g_bytes_new_take(data,size);
    g_free(input);
    LiltVideo *v=lilt_video_open(b,!strcmp(kind,"mp4")?"video/mp4":"video/webm",&err);
    g_bytes_unref(b);
    g_assert_no_error(err);
    g_assert_nonnull(v);
    return v;
}
static guint32 center(const LiltFrame *f) {
    guint32 color;
    memcpy(&color,f->pixels+(f->height/2)*f->stride+4*(f->width/2),4);
    return color & 0xffffff;
}
static gboolean red(guint32 color) {
    return (color>>16)>220 && (color&0xff)<25;
}
static gboolean blue(guint32 color) {
    return (color>>16)<25 && (color&0xff)>220;
}
static void play(gconstpointer filetype) {
    LiltVideo *v=fixture(filetype);
    GError *err=NULL;
    LiltFrame f={0};
    g_assert_cmpint(lilt_video_duration_us(v),==,2000000);
    gint64 prev=-1;
    for (int i=0;i<48;++i) {
        int result=lilt_video_next(v,&f,&err);
        g_assert_no_error(err);
        g_assert_cmpint(result,==,1);
        g_assert_nonnull(f.pixels);
        g_assert_cmpint(f.width,==,96);
        g_assert_cmpint(f.height,==,64);
        g_assert_cmpint(f.stride,==,384);
        g_assert_cmpint(f.pts_us,>,prev);
        g_assert_cmpint(f.pts_us,==,(gint64)i*G_USEC_PER_SEC/24);
        g_assert_true(i<24 ? red(center(&f)) : blue(center(&f)));
        prev=f.pts_us;
    }
    g_test_message("48 frames first=0us last=%" G_GINT64_FORMAT "us; red then blue",prev);
    for (int i=0;i<2;i++) {
        g_assert_cmpint(lilt_video_next(v,&f,&err),==,0);
        g_assert_null(f.pixels);
        g_assert_no_error(err);
    }
    g_assert_true(lilt_video_seek(v,1010000,&err));
    g_assert_cmpint(lilt_video_next(v,&f,&err),==,1);
    g_assert_true(blue(center(&f)));
    g_assert_cmpint(f.pts_us,==,1041666);
    g_assert_true(lilt_video_seek(v,0,&err));
    g_assert_cmpint(lilt_video_next(v,&f,&err),==,1);
    g_assert_true(red(center(&f)));
    g_assert_cmpint(f.pts_us,==,0);
    g_assert_true(lilt_video_seek(v,G_MAXINT64,&err));
    g_assert_cmpint(lilt_video_next(v,&f,&err),==,0);
    g_assert_no_error(err);
    g_assert_false(lilt_video_seek(v,-1,&err));
    g_assert_nonnull(err);
    g_clear_error(&err);
    lilt_video_free(v);
}
static void invalid(void) {
    GError *err=NULL;
    static const char garbage[]="\x00\x00\x00\x10" "ftypmp42invalidmp4";
    GBytes *b=g_bytes_new_static(garbage,sizeof garbage-1);
    g_assert_null(lilt_video_open(b,"video/webm",&err));
    g_assert_nonnull(err); g_clear_error(&err);
    g_assert_null(lilt_video_open(b,"text/html",&err));
    g_assert_nonnull(err); g_clear_error(&err);
    g_assert_null(lilt_video_open(b,"video/mp4",&err));
    g_assert_nonnull(err); g_clear_error(&err);
    g_bytes_unref(b);
    gsize n=16u*1024u*1024u+1;
    char *p=g_malloc0(n);
    memcpy(p+4,"ftyp",4);
    b=g_bytes_new_take(p,n);
    g_assert_null(lilt_video_open(b,"video/mp4",&err));
    g_assert_nonnull(err); g_clear_error(&err);
    g_bytes_unref(b);
    g_assert_null(lilt_video_open(NULL,NULL,&err));
    g_assert_nonnull(err); g_clear_error(&err);
    lilt_video_free(NULL);
}
static gpointer cancel_soon(gpointer data) {
    g_usleep(5000);
    lilt_video_cancel(data);
    return NULL;
}
static void cancellation(void) {
    LiltVideo *v=fixture("mp4");
    GError *err=NULL;
    LiltFrame f;
    GThread *worker=g_thread_new("cancel",cancel_soon,v);
    gint64 now=g_get_monotonic_time();
    int result=lilt_video_next(v,&f,&err);
    g_thread_join(worker);
    if (result==1) result=lilt_video_next(v,&f,&err);
    gint64 latency=g_get_monotonic_time()-now;
    g_test_message("Cancellation returned in %" G_GINT64_FORMAT " us",latency);
    g_assert_cmpint(result,==,-1);
    g_assert_cmpint(latency,<,2*G_USEC_PER_SEC);
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CANCELLED);
    g_clear_error(&err);
    g_assert_null(f.pixels);
    lilt_video_free(v);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/inline/invalid",invalid);
    g_test_add_data_func("/inline/mp4","mp4",play);
    g_test_add_data_func("/inline/webm","webm",play);
    g_test_add_func("/inline/cancel",cancellation);
    return g_test_run();
}
