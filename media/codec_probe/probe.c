/* Synthetic tracks only. Actual isolated helpers are copied beside this
 * executable by check.sh. Never attach the PCM sink to an output device. */
#include "../dual/dual.h"
#include "../inline_video.h"
#include "../mse/mse.h"
#include "../splitprogress/split.h"

#ifndef LILT_MEDIA_ISOLATED
#error "This probe requires the isolated media path"
#endif

typedef struct {
    const char *file, *container, *video, *audio, *alias;
    gboolean sealed, progressive;
} Case;
#define MP4(file,codec,ok) {file,"video/mp4","video/mp4; codecs=avc1.42c00a", \
    "audio/mp4; codecs=\"" codec "\"","video/mp4; codecs=\"" codec "\"",ok,ok}
#define WEBM(file,codec,live) {file,"video/webm","video/webm; codecs=vp9", \
    "audio/webm; codecs=\"" codec "\"","video/webm; codecs=\"" codec "\"",TRUE,live}
static const Case cases[]={
    MP4("audio.mp4","mp4a.40.2",TRUE),
    WEBM("audio.webm","opus",TRUE),
    WEBM("vorbis.webm","vorbis",FALSE),
    MP4("libopus.mp4","Opus",FALSE),
    MP4("flac.mp4","fLaC",FALSE)
};

static GBytes *fixture(const char *name) {
    gsize n;
    gchar *data;
    g_assert_true(g_file_get_contents(name,&data,&n,NULL));
    return g_bytes_new_take(data,n);
}
static guint level(const guint8 *pcm) {
    guint max=0;
    for (guint i=0;i<LILT_PCM_BYTES;i+=2) {
        int x=(gint16)(pcm[i]|(pcm[i+1]<<8));
        if ((guint)ABS(x)>max) max=ABS(x);
    }
    return max;
}
static int color(const guint8 *p,guint stride) {
    p+=32*stride+48*4;
    if (p[2]>210 && p[0]<30) return 0;
    g_assert_true(p[0]>210 && p[2]<30);
    return 1;
}

static void sealed(const Case *c,GBytes *v,GBytes *a) {
    GError *err=NULL;
    GBytes *mux=lilt_dual_mux(v,a,c->container,0,NULL,&err);
    if (!c->sealed) {
        g_assert_null(mux);
        g_assert_error(err,G_IO_ERROR,G_IO_ERROR_INVALID_DATA);
        g_test_message("sealed: rejected by isolated track assembler (%s)",err->message);
        g_clear_error(&err);
        return;
    }
    g_assert_no_error(err);
    g_assert_nonnull(mux);
    LiltMse *check=lilt_mse_new(c->container,NULL);
    g_assert_true(lilt_mse_append(check,g_bytes_get_data(mux,NULL),g_bytes_get_size(mux),NULL));
    GBytes *validated=lilt_mse_end(check,&err);
    g_assert_no_error(err);
    g_assert_true(g_bytes_equal(mux,validated));
    g_bytes_unref(validated);
    lilt_mse_free(check);
    LiltVideo *video=lilt_video_open(mux,c->container,&err);
    g_assert_no_error(err);
    g_assert_nonnull(video);
    gint64 blue=-1, quiet=-1, last=-1;
    guint colors[2]={0}, peak=0, tail=0;
    LiltFrame f;
    for (;;) {
        int rc=lilt_video_next(video,&f,&err);
        g_assert_no_error(err);
        g_assert_cmpint(rc,>=,0);
        if (!rc) break;
        g_assert_cmpint(f.pts_us,>,last);
        g_assert_cmpuint(f.width,==,96);
        g_assert_cmpuint(f.height,==,64);
        last=f.pts_us;
        int idx=color(f.pixels,f.stride);
        if (idx && blue<0) blue=last;
        if (!idx) g_assert_cmpint(blue,<,0);
        colors[idx]++;
        guint n=colors[0]+colors[1];
        g_assert_cmpuint(n,<=,50);
        if (n<=40) {
            guint8 pcm[LILT_PCM_BYTES];
            g_assert_true(lilt_video_read_pcm(video,last,pcm));
            guint amp=level(pcm);
            if (n>=4 && n<=20) peak=MAX(peak,amp);
            if (n>=32) tail=MAX(tail,amp);
            if (quiet<0 && n>=20 && amp<100) quiet=last;
        }
    }
    g_test_message("sealed: %u red/%u blue, transition %"G_GINT64_FORMAT" us, last %"G_GINT64_FORMAT
                   " us, PCM %u -> %u, quiet %"G_GINT64_FORMAT" us",
                   colors[0],colors[1],blue,last,peak,tail,quiet);
    g_assert_cmpuint(colors[0],>=,23);
    g_assert_cmpuint(colors[1],>=,23);
    g_assert_cmpuint(peak,>,1000);
    g_assert_cmpuint(tail,<,100);
    g_assert_cmpint(ABS(blue-1000000),<,100000);
    g_assert_cmpint(ABS(blue-quiet),<,100000);
    lilt_video_free(video);
    g_bytes_unref(mux);
}

/* Locate a real segment boundary using the same structural parser as MSE.
 * This parser takes the container family; it doesn't identify track codecs. */
static gsize cut(const Case *c,GBytes *data) {
    gsize n;
    const guint8 *p=g_bytes_get_data(data,&n);
    LiltMse *m=lilt_mse_new(c->container,NULL);
    gsize i=0;
    while (i<n && !lilt_mse_segments(m)) {
        g_assert_true(lilt_mse_append(m,p+i,1,NULL));
        i++;
    }
    lilt_mse_free(m);
    g_assert_cmpuint(i,<,n);
    return i;
}

static void progressive(const Case *c,GBytes *video,GBytes *audio,const char *decl) {
    GError *err=NULL;
    LiltSplit *pair=lilt_split_new(c->video,decl,0,&err);
    if (!c->progressive) {
        g_assert_null(pair);
        g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED);
        g_test_message("progressive: host refused %s (%s)",decl,err->message);
        g_clear_error(&err);
        return;
    }
    g_assert_no_error(err);
    g_assert_nonnull(pair);
    gsize sizes[2], cuts[]={cut(c,video),cut(c,audio)};
    const guint8 *bytes[]={g_bytes_get_data(video,&sizes[0]),g_bytes_get_data(audio,&sizes[1])};
    for (int j=0;j<2;j++)
        g_assert_true(lilt_split_append(pair,j,bytes[j],cuts[j],NULL));
    LiltSplitPresentation view;
    gboolean fed=FALSE, ended=FALSE;
    gint64 blue=-1,quiet=-1,last=-1,stall=-1;
    guint early=0,tail=0,previous=0,at_stall=0;
    for (guint i=0;i<2000;i++) {
        LiltPresentationState state=lilt_split_tick(pair,1+(gint64)i*16000,&view);
        LiltPresentation *m=&view.media;
        if (state==LILT_PRESENTATION_FAILED) g_error("%s",m->error);
        g_assert_cmpint(m->position_us,>=,last);
        last=m->position_us;
        if (m->pixels) {
            g_assert_cmpuint(m->width,==,96);
            g_assert_cmpuint(m->height,==,64);
            int index=color(m->pixels,m->stride);
            if (index && blue<0) blue=m->frame_us;
            if (!index) g_assert_cmpint(blue,<,0);
        }
        if (!fed) early=MAX(early,m->peak);
        if (view.audio_us>1300000) tail=MAX(tail,m->peak);
        if (view.audio_us>1000000 && m->samples>previous && m->peak<100 && quiet<0)
            quiet=view.audio_us;
        previous=m->samples;
        if (!fed && state==LILT_PRESENTATION_STARVED && m->position_us>100000) {
            g_assert_nonnull(m->pixels);
            g_assert_cmpint(color(m->pixels,m->stride),==,0);
            g_assert_cmpuint(early,>,1000);
            g_assert_cmpuint(m->samples,>,2400);
            at_stall=m->samples;
            stall=m->position_us;
            for (int j=0;j<2;j++) {
                g_assert_true(lilt_split_append(pair,j,bytes[j]+cuts[j],sizes[j]-cuts[j],NULL));
                g_assert_true(lilt_split_finish(pair,j,NULL));
            }
            fed=TRUE;
        }
        if (state==LILT_PRESENTATION_ENDED) { ended=TRUE; break; }
        g_usleep(900);
    }
    g_test_message("progressive: %s first stall=%"G_GINT64_FORMAT" us (%u samples), "
                   "frames=%u, transition=%"G_GINT64_FORMAT" us, samples=%u, PCM %u -> %u, "
                   "quiet=%"G_GINT64_FORMAT" us, end=%"G_GINT64_FORMAT" us",decl,stall,at_stall,
                   view.media.frames,blue,view.media.samples,early,tail,quiet,last);
    g_assert_true(fed && ended);
    g_assert_cmpuint(view.media.frames,==,48);
    g_assert_cmpuint(view.media.samples,>=,47500);
    g_assert_cmpuint(view.media.samples,<=,49000);
    g_assert_cmpint(ABS(blue-1000000),<,100000);
    g_assert_cmpint(ABS(blue-quiet),<,100000);
    g_assert_cmpint(ABS(last-2000000),<,100000);
    g_assert_cmpuint(tail,<,100);
    lilt_split_free(pair);
}
static void probe(gconstpointer opaque) {
    const Case *c=opaque;
    gboolean mp4=!strcmp(c->container,"video/mp4");
    GBytes *v=fixture(mp4?"video.mp4":"video.webm"), *a=fixture(c->file);
    int alias=lilt_mse_track_kind(c->alias,NULL);
    int canonical=lilt_mse_track_kind(c->audio,NULL);
    g_test_message("MIME role: %s=%d, %s=%d; 0=not advertised, negative=audio",
                   c->audio,canonical,c->alias,alias);
    g_assert_cmpint(canonical,==,c->sealed?(mp4?-1:-2):0);
    g_assert_true(alias==0 || alias==canonical);
    sealed(c,v,a);
    progressive(c,v,a,c->audio);
    if (alias) progressive(c,v,a,c->alias);
    g_bytes_unref(a);
    g_bytes_unref(v);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    for (guint i=0;i<G_N_ELEMENTS(cases);i++) {
        gchar *path=g_strconcat("/codec/",cases[i].file,NULL);
        g_test_add_data_func(path,&cases[i],probe);
        g_free(path);
    }
    return g_test_run();
}
