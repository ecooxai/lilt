#include "dual.h"
#include "../inline_video.h"
#include "../mse/mse.h"
#include <string.h>
#ifndef LILT_MEDIA_ISOLATED
#error This test requires the isolated playback target
#endif

static GBytes *fixture(const char *role,const char *fmt) {
    char *name=g_strdup_printf("%s.%s",role,fmt), *data=NULL;
    gsize n;
    g_assert_true(g_file_get_contents(name,&data,&n,NULL));
    g_free(name);
    return g_bytes_new_take(data,n);
}
static int peak(const guint8 *p) {
    int max=0;
    for (int i=0;i<LILT_PCM_BYTES;i+=2) {
        int x=(gint16)(p[i]|p[i+1]<<8);
        max=MAX(max,ABS(x));
    }
    return max;
}
static void play(GBytes *data,const char *mime) {
    GError *err=NULL;
    LiltVideo *v=lilt_video_open(data,mime,&err);
    g_assert_no_error(err);
    g_assert_nonnull(v);
    int red=0,blue=0,early=-1,late=-1;
    gint64 change=-1,quiet=-1,previous=-1;
    guint8 pcm[LILT_PCM_BYTES];
    LiltFrame frame;
    for (;;) {
        int rc=lilt_video_next(v,&frame,&err);
        g_assert_no_error(err);
        g_assert_cmpint(rc,>=,0);
        if (!rc) break;
        g_assert_cmpint(frame.width,==,96);
        g_assert_cmpint(frame.height,==,64);
        g_assert_cmpint(frame.pts_us,>,previous);
        previous=frame.pts_us;
        const guint8 *rgb=frame.pixels+frame.stride*32+48*4;
        if (rgb[2]>210 && rgb[0]<30) {
            g_assert_cmpint(blue,==,0);
            ++red;
        } else {
            g_assert_cmpint(rgb[0],>,210);
            g_assert_cmpint(rgb[2],<,30);
            if (!blue) change=frame.pts_us;
            ++blue;
        }
        if (red+blue<=40) {
            g_assert_true(lilt_video_read_pcm(v,frame.pts_us,pcm));
            int level=peak(pcm);
            if (red+blue==9) early=level;
            if (red+blue==37) late=level;
            if (early>0 && quiet<0 && level<100) quiet=frame.pts_us;
        }
        g_assert_cmpint(red+blue,<=,50);
    }
    g_assert_cmpint(red,>=,23);
    g_assert_cmpint(blue,>=,23);
    g_assert_cmpint(early,>,1000);
    g_assert_cmpint(late,>=,0);
    g_assert_cmpint(late,<,100);
    g_assert_cmpint(quiet,>,0);
    g_assert_cmpint(ABS(change-quiet),<=,100000);
    g_assert_true(lilt_video_seek(v,1500000,&err));
    g_assert_cmpint(lilt_video_next(v,&frame,&err),==,1);
    g_assert_cmpint(frame.pts_us,==,1500000);
    g_assert_cmpuint(frame.pixels[0],>,210);
    g_assert_true(lilt_video_read_pcm(v,frame.pts_us,pcm));
    g_assert_cmpint(peak(pcm),<,100);
    g_test_message("%s %d red, %d blue; change=%" G_GINT64_FORMAT
                   "us, quiet=%" G_GINT64_FORMAT "us, PCM %d -> %d, seek 1.5s",
                   mime,red,blue,change,quiet,early,late);
    lilt_video_free(v);
}
static void combine(gconstpointer ext) {
    const char *fmt=ext, *mime=!strcmp(fmt,"mp4")?"video/mp4":"video/webm";
    GBytes *v=fixture("video",fmt), *a=fixture("audio",fmt);
    GError *err=NULL;
    const int offsets[]={0,250000,-125000};
    for (guint i=0;i<G_N_ELEMENTS(offsets);++i) {
        GBytes *out=lilt_dual_mux(v,a,mime,offsets[i],NULL,&err);
        g_assert_no_error(err);
        g_assert_nonnull(out);
        gsize n;
        const guint8 *p=g_bytes_get_data(out,&n);
        g_assert_cmpuint(n,<=,LILT_DUAL_MAX_BYTES);
        char *name=g_strdup_printf("mux%d.%s",offsets[i],fmt);
        g_assert_true(g_file_set_contents(name,(const char *)p,n,NULL));
        g_free(name);
        LiltMse *b=lilt_mse_new(mime,&err);
        g_assert_true(lilt_mse_append(b,p,n,&err));
        GBytes *sealed=lilt_mse_end(b,&err);
        g_assert_no_error(err);
        g_assert_true(g_bytes_equal(out,sealed));
        g_bytes_unref(sealed);
        lilt_mse_free(b);
        if (i==0) play(out,mime);
        g_bytes_unref(out);
    }
    g_bytes_unref(v);
    g_bytes_unref(a);
}
static void policy(void) {
    GBytes *v=fixture("video","mp4"), *a=fixture("audio","mp4");
    GError *err=NULL;
    GCancellable *cancel=g_cancellable_new();
    g_cancellable_cancel(cancel);
    g_assert_null(lilt_dual_mux(v,a,"video/mp4",0,cancel,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CANCELLED);
    g_clear_error(&err);
    g_object_unref(cancel);
    g_assert_null(lilt_dual_mux(v,a,"video/mp4",5000001,NULL,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT);
    g_clear_error(&err);
    g_assert_null(lilt_dual_mux(a,v,"video/mp4",0,NULL,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_INVALID_DATA);
    g_clear_error(&err);
    GBytes *large=g_bytes_new_take(g_malloc0(LILT_DUAL_MAX_BYTES),LILT_DUAL_MAX_BYTES);
    g_assert_null(lilt_dual_mux(large,a,"video/mp4",0,NULL,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE);
    g_clear_error(&err);
    g_bytes_unref(large);
    g_bytes_unref(v);
    g_bytes_unref(a);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/dual/policy",policy);
    g_test_add_data_func("/dual/mp4","mp4",combine);
    g_test_add_data_func("/dual/webm","webm",combine);
    return g_test_run();
}
