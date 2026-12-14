#include "mse.h"
#include "../inline_video.h"
#include <stdint.h>

#ifndef LILT_MEDIA_ISOLATED
#error This test requires the isolated media worker
#endif

typedef struct {
    const char *name,*type,*mime;
} Fixture;
static const Fixture mp4={"segments.mp4","video/mp4; codecs=\"avc1.42c00a, mp4a.40.2\"","video/mp4"};
static const Fixture webm={"segments.webm","video/webm; codecs=\"vp9, opus\"","video/webm"};

static void types(void) {
    const char *yes[]={"video/mp4"," VIDEO/WEBM ","video/webm; codecs=vp8",
        "video/webm;codecs=\"vp09.00.10.08, opus\"","video/webm; codecs=\"vp9,vorbis\"",
        "video/mp4; codecs = \"avc3.4D401E,mp4a.40.2\"","video/mp4; codecs=avc1",
        "video/webm; codecs=vp09.02.51.10.01.09.16.09.01",mp4.type,webm.type};
    const char *no[]={NULL,"","audio/mp4","video/mp4;","video/ogg","video/webm;codecs=",
        "video/webm;codecs=avc1.42c00a","video/mp4;codecs=mp4a.40.2",
        "video/mp4;codecs=\"avc1.FFFFF\"","video/mp4;codecs=avc1.42e01Z",
        "video/mp4;codecs=vp9","video/webm;codecs=vp09.00.10.10",
        "video/webm;codecs=vp09.00.10.0","video/webm;codecs=vp09.00.10.08.",
        "video/webm;codecs=vp9,","video/webm;codecs=vp9,vp8",
        "video/webm;codecs=vp9,opus,vorbis","video/mp4;extra=1","video/mp4\r\n"};
    for (guint i=0;i<G_N_ELEMENTS(yes);++i) g_assert_true(lilt_mse_supported(yes[i]));
    for (guint i=0;i<G_N_ELEMENTS(no);++i) g_assert_false(lilt_mse_type_ok(no[i]));
    int vorbis=0;
    g_assert_cmpint(lilt_mse_track_kind("video/mp4;codecs=mp4a.40.2",NULL),==,-1);
    g_assert_cmpint(lilt_mse_track_info("video/webm;tag=vorbis;codecs=opus",NULL,&vorbis),==,-2);
    g_assert_false(vorbis);
    g_assert_cmpint(lilt_mse_track_info("audio/webm;codecs=vorbis;test=\"6\"",NULL,&vorbis),==,-2);
    g_assert_true(vorbis);
    g_assert_cmpint(lilt_mse_track_kind("video/webm;test=\"x;xx\\\"\";codecs=\"vp9\"",NULL),==,2);
    g_assert_cmpint(lilt_mse_track_kind("video/webm;codecs=\"vp9\";codecs=opus",NULL),==,0);
    g_assert_cmpint(lilt_mse_track_kind("video/webm;codecs=\"vp9\";tag=\"abc",NULL),==,0);
    g_assert_cmpint(lilt_mse_track_kind("video/webm;codecs=vp9;",NULL),==,0);
    g_assert_cmpint(lilt_mse_track_kind("audio/webm;codecs=vp9",NULL),==,0);
    g_assert_cmpint(lilt_mse_track_kind("audio/mp4;codecs=mp4a.40.5",NULL),==,0);
    g_assert_cmpint(lilt_mse_track_kind("audio/mp4;codecs=opus",NULL),==,0);
    g_assert_cmpint(lilt_mse_track_kind("audio/mp4;codecs=flac",NULL),==,0);
    char long_type[LILT_MSE_MAX_TYPE+2];
    memset(long_type,' ',sizeof long_type);
    memcpy(long_type,"video/mp4",9);
    long_type[sizeof long_type-1]=0;
    g_assert_false(lilt_mse_type_ok(long_type));
    GError *err=NULL;
    g_assert_null(lilt_mse_new("audio/mp4",&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED);
    g_clear_error(&err);
    g_test_message("%u supported and %u unsupported MIME declarations",
                   (guint)G_N_ELEMENTS(yes),(guint)G_N_ELEMENTS(no)+1);
}
static void quotas(void) {
    GError *err=NULL;
    LiltMse *b=lilt_mse_new(mp4.type,&err);
    g_assert_nonnull(b);
    g_assert_true(lilt_mse_append(b,NULL,0,&err));
    g_assert_false(lilt_mse_append(b,NULL,1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT);
    g_clear_error(&err);
    guint8 *bytes=g_malloc0(LILT_MSE_MAX_BYTES+1u);
    g_assert_false(lilt_mse_append(b,bytes,LILT_MSE_MAX_BYTES+1u,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE);
    g_assert_cmpuint(lilt_mse_size(b),==,0);
    g_clear_error(&err);
    /* A single 16 MiB ftyp box, to exercise both quotas without any decoder. */
    bytes[0]=1;
    memcpy(bytes+4,"ftyp",4);
    for (guint i=0;i<LILT_MSE_MAX_APPENDS;++i)
        g_assert_true(lilt_mse_append(b,bytes+i,1,&err));
    g_assert_false(lilt_mse_append(b,bytes,1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE);
    g_clear_error(&err);
    lilt_mse_reset(b);
    g_assert_true(lilt_mse_append(b,bytes,LILT_MSE_MAX_BYTES,&err));
    g_assert_false(lilt_mse_append(b,bytes,1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE);
    g_clear_error(&err);
    g_assert_cmpuint(lilt_mse_size(b),==,LILT_MSE_MAX_BYTES);
    g_free(bytes);
    lilt_mse_free(b);
}
static guint8 *read_fixture(const Fixture *fixture,gsize *size) {
    char *bytes=NULL;
    GError *err=NULL;
    g_assert_true(g_file_get_contents(fixture->name,&bytes,size,&err));
    g_assert_no_error(err);
    return (guint8 *)bytes;
}
static void transaction(gconstpointer data) {
    const Fixture *f=data;
    GError *err=NULL;
    gsize n=0;
    guint8 *bytes=read_fixture(f,&n);
    LiltMse *b=lilt_mse_new(f->type,&err);
    g_assert_nonnull(b);
    g_assert_cmpstr(lilt_mse_mime(b),==,f->mime);
    g_assert_null(lilt_mse_end(b,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_PARTIAL_INPUT);
    g_clear_error(&err);
    g_assert_true(lilt_mse_append(b,bytes,n-1,&err));
    g_assert_null(lilt_mse_end(b,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_PARTIAL_INPUT);
    g_clear_error(&err);
    g_assert_true(lilt_mse_append(b,bytes+n-1,1,&err));
    GBytes *whole=lilt_mse_end(b,&err);
    g_assert_no_error(err);
    g_assert_nonnull(whole);
    g_assert_false(lilt_mse_append(b,bytes,1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CLOSED);
    g_clear_error(&err);
    g_assert_null(lilt_mse_end(b,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CLOSED);
    g_clear_error(&err);
    lilt_mse_reset(b);
    g_assert_cmpuint(lilt_mse_size(b),==,0);
    g_assert_cmpuint(lilt_mse_segments(b),==,0);
    const guint8 broken[16]={0};
    g_assert_false(lilt_mse_append(b,broken,sizeof broken,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_INVALID_DATA);
    g_clear_error(&err);
    g_assert_false(lilt_mse_append(b,bytes,n,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CLOSED);
    g_clear_error(&err);
    lilt_mse_reset(b);
    for (gsize i=0;i<n;++i) g_assert_true(lilt_mse_append(b,bytes+i,1,&err));
    GBytes *split=lilt_mse_end(b,&err);
    g_assert_no_error(err);
    g_assert_nonnull(split);
    g_assert_cmpuint(lilt_mse_segments(b),>=,3);
    g_assert_cmpuint(lilt_mse_size(b),==,n);
    g_test_message("%s: %" G_GSIZE_FORMAT " single-byte appends, %u segments",
                   f->mime,n,lilt_mse_segments(b));
    lilt_mse_free(b);
    memset(bytes,0,n);
    g_free(bytes);
    g_assert_true(g_bytes_equal(split,whole));
    g_bytes_unref(split);
    g_bytes_unref(whole);
}

static int pcm_peak(const guint8 *pcm) {
    int peak=0;
    for (guint i=0;i<LILT_PCM_BYTES;i+=2) {
        int sample=(gint16)(pcm[i] | ((guint16)pcm[i+1]<<8));
        peak=MAX(peak,ABS(sample));
    }
    return peak;
}
static void decode(gconstpointer data) {
    const Fixture *f=data;
    GError *err=NULL;
    gsize n=0;
    guint8 *input=read_fixture(f,&n);
    LiltMse *b=lilt_mse_new(f->type,&err);
    const guint sizes[]={1,11,2,173,74,4096,65,15,1023};
    guint appends=0;
    for (gsize i=0;i<n;) {
        guint next=sizes[appends%G_N_ELEMENTS(sizes)];
        gsize count=MIN(n-i,next);
        g_assert_true(lilt_mse_append(b,input+i,count,&err));
        i+=count;
        ++appends;
    }
    g_free(input);
    GBytes *content=lilt_mse_end(b,&err);
    g_assert_no_error(err);
    g_assert_nonnull(content);
    LiltVideo *v=lilt_video_open(content,lilt_mse_mime(b),&err);
    g_assert_no_error(err);
    g_assert_nonnull(v);
    g_bytes_unref(content);
    lilt_mse_free(b);
    guint frames=0,red=0,blue=0;
    int early=-1,late=-1;
    LiltFrame frame;
    gint64 previous=-1;
    for (;;) {
        int rc=lilt_video_next(v,&frame,&err);
        g_assert_no_error(err);
        g_assert_cmpint(rc,>=,0);
        if (rc==0) break;
        g_assert_cmpint(frame.width,==,96);
        g_assert_cmpint(frame.height,==,64);
        g_assert_cmpint(frame.pts_us,>,previous);
        previous=frame.pts_us;
        const guint8 *color=frame.pixels+32*frame.stride+48*4;
        if (color[2]>215 && color[0]<30) {
            g_assert_cmpuint(blue,==,0);
            ++red;
        } else if (color[0]>215 && color[2]<30) ++blue;
        else g_error("Unexpected frame color");
        guint8 pcm[LILT_PCM_BYTES];
        if (frames<=36) {
            g_assert_true(lilt_video_read_pcm(v,frame.pts_us,pcm));
            if (frames==8) early=pcm_peak(pcm);
            if (frames==36) late=pcm_peak(pcm);
        }
        ++frames;
        g_assert_cmpuint(frames,<=,51);
    }
    g_assert_cmpuint(red,>=,22);
    g_assert_cmpuint(blue,>=,22);
    g_assert_cmpint(early,>,1200);
    g_assert_cmpint(late,>=,0);
    g_assert_cmpint(late,<,100);
    g_assert_true(lilt_video_seek(v,1500000,&err));
    g_assert_cmpint(lilt_video_next(v,&frame,&err),==,1);
    g_assert_cmpint(frame.pts_us,==,1500000);
    g_assert_cmpuint(frame.pixels[0],>,215);
    g_assert_no_error(err);
    g_test_message("%s: %u appends, %u red / %u blue, PCM %d / %d, 1.5s seek",
                   f->mime,appends,red,blue,early,late);
    lilt_video_free(v);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/mse/types",types);
    g_test_add_func("/mse/quota",quotas);
    g_test_add_data_func("/mse/state/mp4",&mp4,transaction);
    g_test_add_data_func("/mse/state/webm",&webm,transaction);
    g_test_add_data_func("/mse/decoder/mp4",&mp4,decode);
    g_test_add_data_func("/mse/decoder/webm",&webm,decode);
    return g_test_run();
}
