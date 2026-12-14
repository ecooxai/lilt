/* Offline mux and split fixture alignment. No SDL or device output. */
#include "../replay/replay.h"
#include "../dual/dual.h"
#include "../inline_video.h"
#include "../mse/mse.h"
#include "../timeline/timeline.h"
#include <string.h>

typedef struct {
    GBytes *bytes;
    gsize end[3],sent;
} Input;
typedef struct {
    LiltReplay *p;
    LiltReplayView view;
    LiltPresentationState state;
    gint64 clock;
} Test;

static GBytes *load(const char *name) {
    gchar *p;
    gsize n;
    g_assert_true(g_file_get_contents(name,&p,&n,NULL));
    return g_bytes_new_take(p,n);
}
static Input source(GBytes *bytes) {
    Input s={.bytes=bytes};
    const guint8 *p=g_bytes_get_data(bytes,&s.end[2]);
    LiltMse *m=lilt_mse_new("video/webm",NULL);
    for (gsize i=0;i<s.end[2] && !s.end[1];i++) {
        g_assert_true(lilt_mse_append(m,p+i,1,NULL));
        guint unit=lilt_mse_segments(m);
        if (unit==1 && !s.end[0]) s.end[0]=i+1;
        if (unit==3) s.end[1]=i+1;
    }
    lilt_mse_free(m);
    g_assert_true(s.end[0] && s.end[0]<s.end[1] && s.end[1]<s.end[2]);
    return s;
}
static LiltTimeline feed(Test *t,Input *s,gboolean audio,int part) {
    LiltTimeline timeline;
    const guint8 *p=g_bytes_get_data(s->bytes,NULL);
    g_assert_true(lilt_timeline_scan(p,s->end[part],&timeline));
    g_assert_true(lilt_replay_append_bytes(t->p,audio,s->bytes,s->sent,s->end[part]-s->sent,NULL));
    s->sent=s->end[part];
    if (part==2) g_assert_true(lilt_replay_finish(t->p,audio,NULL));
    return timeline;
}
static void tick(Test *t) {
    t->clock+=16000;
    t->state=lilt_replay_tick(t->p,t->clock,&t->view);
    if (t->state==LILT_PRESENTATION_FAILED) g_error("%s",t->view.media.error);
    g_assert_cmpint(t->view.media.frame_us,<=,t->view.media.position_us);
    g_usleep(1200);
}
static void pixel(const guint8 *data,guint width,guint height,guint stride,gboolean blue) {
    g_assert_true(data && width==96 && height==64 && stride==384);
    const guint8 *p=data+32*stride+48*4;
    g_assert_true(p[blue?0:2]>210 && p[blue?2:0]<30);
}
static void picture(Test *t,gboolean blue) {
    LiltPresentation *m=&t->view.media;
    pixel(m->pixels,m->width,m->height,m->stride,blue);
}
static void seek(Test *t,gint64 target,guint lead,gboolean blue) {
    guint64 played=t->view.played_samples;
    guint before=t->view.generation;
    g_assert_true(lilt_replay_seek(t->p,target,NULL));
    for (int i=0;i<800;i++) {
        tick(t);
        if (!t->view.seeking) break;
    }
    g_assert_false(t->view.seeking);
    g_assert_cmpuint(t->view.generation,==,before+1);
    g_assert_cmpuint(t->view.played_samples,==,played);
    g_assert_cmpint(t->view.media.position_us,==,target);
    g_assert_cmpuint(t->view.media.samples,==,(target-lead)*24000/1000000);
    g_assert_cmpuint(t->view.media.peak,==,0);
    picture(t,blue);
}
static void play(GBytes *mux,GBytes *video,GBytes *audio,gboolean split,gboolean vorbis) {
    Test t={.clock=10000};
    guint lead=vorbis?3000:0, total=vorbis?48480:48000;
    const char *codec=vorbis?"audio/webm;codecs=vorbis":"audio/webm;codecs=opus";
    Input v=source(split?video:mux),a={0};
    if (split) a=source(audio);
    t.p=split?lilt_replay_new_split("video/webm;codecs=vp9",codec,0,NULL):
        lilt_replay_new(vorbis?"video/webm;codecs=\"vp9,vorbis\"":"video/webm;codecs=\"vp9,opus\"",TRUE,NULL);
    g_assert_nonnull(t.p);
    guint high=0;
    gint64 turned=-1,quiet=-1;
    for (int i=0;i<3;i++) {
        LiltTimeline main=feed(&t,&v,FALSE,i);
        LiltTimeline snd=split?feed(&t,&a,TRUE,i):main;
        LiltRanges common;
        g_assert_true(lilt_ranges_intersect(&main.video,&snd.audio,&common));
        g_assert_cmpuint(common.count,==,1);
        g_assert_cmpint(snd.audio.ranges[0].start_us,==,lead);
        if (vorbis && i==2) g_assert_cmpint(snd.audio.ranges[0].end_us,==,2023333);
        guint last=t.view.media.samples;
        LiltPresentation *m=&t.view.media;
        LiltPresentationState goal=i<2?LILT_PRESENTATION_STARVED:LILT_PRESENTATION_ENDED;
        for (int j=0;j<750;j++) {
            tick(&t);
            high=MAX(high,m->peak);
            if (m->pixels && m->frame_us>=1000000 && turned<0) {
                picture(&t,TRUE);
                turned=m->frame_us;
            }
            if (m->samples>last && m->position_us>1000000 && quiet<0 && m->peak<100)
                quiet=m->position_us;
            last=m->samples;
            if (t.state==goal && m->position_us>i*500000+250000) break;
        }
        g_assert_cmpint(t.state,==,goal);
        picture(&t,i>0);
        g_assert_cmpuint(high,>,1000);
        g_print("%s %s %d: coded [%"G_GINT64_FORMAT",%"G_GINT64_FORMAT") us, clock=%"G_GINT64_FORMAT
                ", f=%u, PCM=%u peak=%u; turn=%"G_GINT64_FORMAT" quiet=%"G_GINT64_FORMAT"\n",
                vorbis?"Vorbis":"Opus",split?"split":"mux",i,common.ranges[0].start_us,
                common.ranges[0].end_us,m->position_us,m->frames,m->samples,high,turned,quiet);
        g_assert_cmpint(ABS(common.ranges[0].end_us-m->position_us),<,70000);
        if (!i) {
            g_assert_cmpuint(m->samples,>,6000);
            guint64 played=t.view.played_samples;
            lilt_replay_pause(t.p,TRUE);
            tick(&t); tick(&t);
            g_assert_cmpuint(t.view.played_samples,==,played);
            g_assert_cmpint(t.state,==,LILT_PRESENTATION_PAUSED);
            lilt_replay_pause(t.p,FALSE);
        } else if (i==1) {
            g_assert_cmpint(ABS(turned-1000000),<,50000);
            g_assert_cmpint(ABS(quiet-turned),<,70000);
            lilt_replay_pause(t.p,TRUE);
            seek(&t,250000,lead,FALSE);
            lilt_replay_pause(t.p,FALSE);
            tick(&t); tick(&t);
            g_assert_cmpuint(t.view.media.peak,>,1000);
            seek(&t,1250000,lead,TRUE);
        }
    }
    g_assert_cmpuint(t.view.media.frames,==,48);
    g_assert_cmpuint(t.view.media.samples,==,total);
    seek(&t,500000,lead,FALSE);
    lilt_replay_free(t.p);
}
static void full(GBytes *mux) {
    LiltVideo *v=lilt_video_open(mux,"video/webm",NULL);
    g_assert_nonnull(v);
    for (guint i=0;i<48;i++) {
        LiltFrame f;
        g_assert_cmpint(lilt_video_next(v,&f,NULL),==,1);
        pixel(f.pixels,f.width,f.height,f.stride,i>=24);
        if (i==8 || i==36) {
            guint8 pcm[LILT_PCM_BYTES];
            g_assert_true(lilt_video_read_pcm(v,f.pts_us,pcm));
            int peak=0;
            for (guint j=0;j<LILT_PCM_BYTES;j+=2) {
                int sample=(gint16)(pcm[j]|(pcm[j+1]<<8));
                peak=MAX(peak,ABS(sample));
            }
            g_assert_true(i==8?peak>1000:peak<100);
        }
    }
    lilt_video_free(v);
}
static void verify(gconstpointer data) {
    gboolean vorbis=GPOINTER_TO_INT(data);
    GBytes *v=load("video.webm"),*a=load(vorbis?"vorbis.webm":"audio.webm");
    GBytes *mux=lilt_dual_mux(v,a,"video/webm",0,NULL,NULL);
    g_assert_nonnull(mux);
    full(mux);
    play(mux,v,a,TRUE,vorbis);
    play(mux,v,a,FALSE,vorbis);
    g_bytes_unref(mux);
    g_bytes_unref(a);
    g_bytes_unref(v);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_data_func("/play/vorbis",GINT_TO_POINTER(1),verify);
    g_test_add_data_func("/play/opus",NULL,verify);
    return g_test_run();
}
