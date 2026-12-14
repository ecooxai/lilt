/* Read only locally generated files. No GTK window and no audio devices. */
#include "../dual/dual.h"
#include "../inline_video.h"
#include "../incremental/track_internal.h"
#include "../mse/mse.h"
#include <string.h>

static GBytes *load(const char *path) {
    gchar *raw;
    gsize n;
    g_assert_true(g_file_get_contents(path,&raw,&n,NULL));
    return g_bytes_new_take(raw,n);
}
static guint peak(const guint8 *p,gsize n) {
    int high=0;
    for (gsize i=0;i+1<n;i+=2) {
        int x=(gint16)(p[i]|(p[i+1]<<8));
        high=MAX(high,ABS(x));
    }
    return high;
}
static gboolean blue(const guint8 *p,guint stride) {
    const guint8 *x=p+32*stride+48*4;
    if (x[0]>210 && x[2]<30) return TRUE;
    g_assert_true(x[2]>210 && x[0]<30);
    return FALSE;
}
static void sealed(GBytes *data) {
    LiltVideo *clip=lilt_video_open(data,"video/webm",NULL);
    g_assert_nonnull(clip);
    LiltFrame f;
    guint8 pcm[LILT_PCM_BYTES];
    guint count=0,tone=0,tail=0;
    gint64 turn=-1;
    int rc;
    while ((rc=lilt_video_next(clip,&f,NULL))==1) {
        g_assert_true(f.width==96 && f.height==64);
        gboolean b=blue(f.pixels,f.stride);
        if (b && turn<0) turn=f.pts_us;
        g_assert_cmpint(b,==,count>=24);
        if (count==8 || count==36) {
            g_assert_true(lilt_video_read_pcm(clip,f.pts_us,pcm));
            if (count==8) tone=peak(pcm,sizeof pcm);
            else tail=peak(pcm,sizeof pcm);
        }
        count++;
    }
    g_assert_true(!rc && count==48 && tone>1000 && tail<100 && ABS(turn-1000000)<100000);
    g_print("sealed: %u frames, blue=%"G_GINT64_FORMAT" us, PCM=%u->%u\n",count,turn,tone,tail);
    lilt_video_free(clip);
}
/* Restrict the input at the first and third complete clusters. Demand
 * for more bytes is observed before the next portion is made available. */
static void stream(GBytes *data,gboolean video,gboolean audio,gboolean refused) {
    gsize n,off=0,end[3]={0};
    const guint8 *raw=g_bytes_get_data(data,&n);
    LiltMse *m=lilt_mse_new("video/webm",NULL);
    for (gsize i=0;i<n && !end[1];i++) {
        g_assert_true(lilt_mse_append(m,raw+i,1,NULL));
        guint k=lilt_mse_segments(m);
        if (k==1 && !end[0]) end[0]=i+1;
        if (k==3) end[1]=i+1;
    }
    lilt_mse_free(m);
    end[2]=n;
    g_assert_true(end[0] && end[0]<end[1] && end[1]<n);
    LiltProgress *p=lilt_progress_open_role("video/webm",audio,video!=audio,NULL);
    g_assert_nonnull(p);
    const char *role=!video?"audio":!audio?"video":"mux";
    guint frames=0,samples=0,early=0,late=0;
    gint64 pic=-1,sound=-1,turn=-1,quiet=-1;
    for (int part=0;part<3;part++) {
        g_assert_true(lilt_progress_append(p,raw+off,end[part]-off,NULL));
        off=end[part];
        if (part==2) g_assert_true(lilt_progress_finish(p,NULL));
        for (;;) {
            LiltProgressEvent e;
            LiltProgressStatus rc=lilt_progress_next(p,&e,1500,NULL);
            if (refused) {
                g_assert_cmpint(rc,==,LILT_PROGRESS_ERROR);
                g_print("%s: production progressive decoder refused input\n",role);
                lilt_progress_free(p);
                return;
            }
            if (rc==LILT_PROGRESS_FRAME) {
                g_assert_true(video && e.width==96 && e.height==64 && e.pts_us>pic);
                pic=e.pts_us;
                gboolean b=blue(e.data,e.width*4);
                g_assert_cmpint(b,==,frames>=24);
                if (b && turn<0) turn=pic;
                frames++;
            } else if (rc==LILT_PROGRESS_PCM) {
                g_assert_true(audio && e.samples && e.size==e.samples*2 && e.pts_us>sound);
                samples+=e.samples;
                sound=e.pts_us;
                guint amp=peak(e.data,e.size);
                if (part==0) early=MAX(early,amp);
                if (sound>1250000) late=MAX(late,amp);
                if (sound>1000000 && amp<100 && quiet<0) quiet=sound;
            } else {
                g_assert_cmpint(rc,==,part==2?LILT_PROGRESS_END:LILT_PROGRESS_NEED_BYTES);
                break;
            }
        }
        g_print("%s %s: frames=%u @%"G_GINT64_FORMAT" us; samples=%u @%"G_GINT64_FORMAT
                " us; PCM=%u->%u; blue=%"G_GINT64_FORMAT" quiet=%"G_GINT64_FORMAT" us\n",
                role,part==0?"prefix":part==1?"continued":"end",frames,pic,samples,sound,
                early,late,turn,quiet);
        if (video) {
            if (!part) g_assert_true(frames && frames<24);
            else g_assert_cmpint(ABS(turn-1000000),<,100000);
            if (part==2) g_assert_cmpuint(frames,==,48);
        }
        if (audio) {
            g_assert_true(early>1000 && late<100);
            if (!part) g_assert_true(samples>4800 && samples<24000);
            else g_assert_cmpint(ABS(quiet-1000000),<,100000);
            if (part==2) g_assert_true(samples>47000 && samples<49000);
        }
    }
    lilt_progress_free(p);
}
int main(int argc,char **argv) {
    g_assert_true(argc==2 && (!strcmp(argv[1],"stock") || !strcmp(argv[1],"candidate")));
    gboolean stock=!strcmp(argv[1],"stock");
    GBytes *v=load("video.webm");
    stream(v,TRUE,FALSE,FALSE);
    for (int i=0;i<2;i++) {
        g_print("%s / %s\n",argv[1],i?"Vorbis":"Opus");
        GBytes *a=load(i?"vorbis.webm":"audio.webm");
        GBytes *mux=lilt_dual_mux(v,a,"video/webm",0,NULL,NULL);
        g_assert_nonnull(mux);
        if (stock) sealed(mux);
        stream(a,FALSE,TRUE,stock && i);
        stream(mux,TRUE,TRUE,stock && i);
        g_bytes_unref(mux);
        g_bytes_unref(a);
    }
    g_bytes_unref(v);
    return 0;
}
