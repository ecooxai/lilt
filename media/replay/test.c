#include "replay.h"
#include "../mse/mse.h"
#include <cairo.h>
#include <string.h>

static const char *mux_path,*track_path;
typedef struct {
    const char *ext,*video,*audio;
    guint total;
} Format;
static const Format mp4={"mp4","video/mp4","audio/mp4",48640};
static const Format webm={"webm","video/webm","audio/webm",48000};
typedef struct {
    GBytes *bytes;
    gsize n,cuts[3],sent;
} Source;
typedef struct {
    LiltReplay *p;
    LiltReplayView out;
    LiltPresentationState state;
    gint64 now,horizon,max_tick;
    guint calls;
} Test;

static Source source(const Format *f,gboolean split,gboolean audio) {
    Source s={0};
    g_autofree char *file=g_strdup_printf("%s/%s.%s",split?track_path:mux_path,
        split?(audio?"audio":"video"):"segments",f->ext);
    char *bytes=NULL;
    g_assert_true(g_file_get_contents(file,&bytes,&s.n,NULL));
    s.bytes=g_bytes_new_take(bytes,s.n);
    LiltMse *m=lilt_mse_new(f->video,NULL);
    for (gsize i=0;i<s.n && !s.cuts[2];i++) {
        g_assert_true(lilt_mse_append(m,(guint8 *)bytes+i,1,NULL));
        guint segment=lilt_mse_segments(m);
        if (segment && segment<=3 && !s.cuts[segment-1]) s.cuts[segment-1]=i+1;
    }
    g_assert_cmpuint(s.cuts[0],>,17);
    g_assert_cmpuint(s.cuts[1],>,s.cuts[0]);
    g_assert_cmpuint(s.cuts[2],>,s.cuts[1]);
    g_assert_cmpuint(s.n,>,s.cuts[2]);
    lilt_mse_free(m);
    return s;
}
static void send_to(Test *t,Source *s,gboolean audio,gsize n) {
    g_assert_cmpuint(s->sent,<,n);
    g_assert_cmpuint(n,<=,s->n);
    g_assert_true(lilt_replay_append_bytes(t->p,audio,s->bytes,s->sent,n-s->sent,NULL));
    s->sent=n;
}

static void tick(Test *t) {
    t->now+=20000;
    gint64 start=g_get_monotonic_time();
    t->state=lilt_replay_tick(t->p,t->now,&t->out);
    gint64 elapsed=g_get_monotonic_time()-start;
    t->max_tick=MAX(t->max_tick,elapsed);
    ++t->calls;
    if (t->state==LILT_PRESENTATION_FAILED) g_error("%s",t->out.media.error);
    gint64 lo=-1,hi=-1;
    gboolean range=lilt_replay_range(t->p,&lo,&hi);
    g_assert_cmpint(range,==,(hi>0));
    g_assert_cmpint(lo,==,0);
    g_assert_cmpint(hi,==,t->out.media.buffered_until_us);
    g_assert_cmpint(hi,>=,t->horizon);
    g_assert_cmpint(t->out.media.position_us,<=,hi);
    g_assert_cmpint(t->out.media.frame_us,<=,t->out.media.position_us);
    t->horizon=hi;
    g_usleep(1500);
}

static void picture(Test *t,gboolean blue) {
    LiltPresentation *m=&t->out.media;
    g_assert_nonnull(m->pixels);
    g_assert_cmpuint(m->width,==,96);
    g_assert_cmpuint(m->height,==,64);
    g_assert_cmpuint(m->stride,==,384);
    cairo_surface_t *src=cairo_image_surface_create_for_data((guint8 *)m->pixels,
        CAIRO_FORMAT_RGB24,m->width,m->height,m->stride);
    cairo_surface_t *dst=cairo_image_surface_create(CAIRO_FORMAT_RGB24,192,128);
    cairo_t *cr=cairo_create(dst);
    cairo_scale(cr,2,2);
    cairo_set_source_surface(cr,src,0,0);
    cairo_paint(cr);
    g_assert_cmpint(cairo_status(cr),==,CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(dst);
    const guint8 *b=cairo_image_surface_get_data(dst)+64*cairo_image_surface_get_stride(dst)+96*4;
    g_assert_cmpuint(b[blue?0:2],>,210);
    g_assert_cmpuint(b[blue?2:0],<,30);
    cairo_destroy(cr);
    cairo_surface_destroy(dst);
    cairo_surface_destroy(src);
}

static void hold(Test *t,gboolean blue) {
    LiltReplayView saved=t->out;
    LiltPresentationState state=t->state;
    for (int i=0;i<5;i++) {
        tick(t);
        g_assert_cmpint(t->state,==,state);
        g_assert_cmpint(t->out.media.position_us,==,saved.media.position_us);
        g_assert_cmpint(t->out.media.frame_us,==,saved.media.frame_us);
        g_assert_cmpuint(t->out.media.samples,==,saved.media.samples);
        g_assert_cmpuint(t->out.played_samples,==,saved.played_samples);
        g_assert_cmpuint(t->out.media.peak,==,0);
        picture(t,blue);
    }
}
static void wait_seek(Test *t,gint64 target,gboolean held_blue,gboolean expect_blue) {
    guint generation=t->out.generation;
    guint64 played=t->out.played_samples;
    for (int i=0;i<600;i++) {
        tick(t);
        if (!t->out.seeking) break;
        g_assert_cmpint(t->out.target_us,==,target);
        picture(t,held_blue);
    }
    g_assert_false(t->out.seeking);
    g_assert_cmpuint(t->out.generation,==,generation+1);
    g_assert_cmpint(t->out.media.position_us,==,target);
    g_assert_cmpuint(t->out.played_samples,==,played);
    g_assert_cmpint(t->out.media.peak,==,0);
    g_assert_cmpint(ABS((int)t->out.media.samples-(int)(target*24000/G_USEC_PER_SEC)),<=,1);
    picture(t,expect_blue);
}

static void exercise(const Format *f,gboolean split) {
    Source v=source(f,split,FALSE),a={0};
    if (split) a=source(f,TRUE,TRUE);
    Test t={.now=100000};
    t.p=split?lilt_replay_new_split(f->video,f->audio,0,NULL):
              lilt_replay_new(f->video,TRUE,NULL);
    g_assert_nonnull(t.p);
    g_assert_false(lilt_replay_range(t.p,NULL,NULL));
    send_to(&t,&v,FALSE,17);
    if (split) send_to(&t,&a,TRUE,17);
    for (int i=0;i<500;i++) {
        tick(&t);
        if (t.out.need_video && (!split || t.out.need_audio)) break;
    }
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_STARVED);
    g_assert_cmpint(t.horizon,==,0);
    send_to(&t,&v,FALSE,v.cuts[0]);
    if (split) send_to(&t,&a,TRUE,a.cuts[0]);
    guint peak=0;
    for (int i=0;i<500;i++) {
        tick(&t);
        peak=MAX(peak,t.out.media.peak);
        if (t.state==LILT_PRESENTATION_STARVED && t.out.media.position_us>350000) break;
    }
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_STARVED);
    g_assert_cmpint(t.horizon,>,350000);
    g_assert_cmpint(t.horizon,<,650000);
    gint64 prefix=t.horizon;
    g_assert_cmpuint(peak,>,1000);
    hold(&t,FALSE);
    /* Seek beyond the first contiguous range, check that its image stays
     * visible. Complete the target without providing either final chunk. */
    g_assert_true(lilt_replay_seek(t.p,1250000,NULL));
    tick(&t);
    g_assert_true(t.out.seeking);
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_STARVED);
    hold(&t,FALSE);
    send_to(&t,&v,FALSE,v.cuts[2]);
    if (split) send_to(&t,&a,TRUE,a.cuts[2]);
    wait_seek(&t,1250000,FALSE,TRUE);
    g_assert_cmpint(t.horizon,>=,1250000);
    /* Restart the child on a backwards seek while paused. The last queued
     * target replaces the first, and the already decoded range survives. */
    gint64 warm=t.horizon;
    lilt_replay_pause(t.p,TRUE);
    g_assert_true(lilt_replay_seek(t.p,310000,NULL));
    g_assert_true(lilt_replay_seek(t.p,250000,NULL));
    gint64 start=g_get_monotonic_time();
    wait_seek(&t,250000,TRUE,FALSE);
    gint64 rewind=g_get_monotonic_time()-start;
    g_assert_cmpint(t.horizon,>=,warm);
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_PAUSED);
    hold(&t,FALSE);
    lilt_replay_pause(t.p,FALSE);
    tick(&t); tick(&t);
    g_assert_cmpuint(t.out.media.peak,>,1000);
    g_assert_true(lilt_replay_seek(t.p,1800000,NULL));
    for (int i=0;i<500;i++) {
        tick(&t);
        if (t.state==LILT_PRESENTATION_STARVED && t.out.seeking) break;
    }
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_STARVED);
    g_assert_true(t.out.seeking);
    hold(&t,FALSE);
    send_to(&t,&v,FALSE,v.n);
    g_assert_true(lilt_replay_finish(t.p,FALSE,NULL));
    if (split) {
        send_to(&t,&a,TRUE,a.n);
        g_assert_true(lilt_replay_finish(t.p,TRUE,NULL));
    }
    g_bytes_unref(v.bytes);
    if (split) g_bytes_unref(a.bytes);
    wait_seek(&t,1800000,FALSE,TRUE);
    for (int i=0;i<500 && t.state!=LILT_PRESENTATION_ENDED;i++) tick(&t);
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_ENDED);
    g_assert_cmpuint(t.out.media.samples,==,f->total);
    g_assert_cmpuint(t.out.media.frames,==,48);
    gint64 length=t.horizon;
    guint64 played=t.out.played_samples;
    g_assert_true(lilt_replay_restart(t.p,NULL));
    guint red=0,blue=0;
    for (int i=0;i<600;i++) {
        tick(&t);
        if (t.out.seeking) continue;
        if (t.out.media.position_us>200000 && t.out.media.position_us<600000) {
            picture(&t,FALSE);
            g_assert_cmpuint(t.out.media.peak,>,500);
            ++red;
        }
        if (t.out.media.position_us>1400000 && t.out.media.position_us<1800000) {
            picture(&t,TRUE);
            g_assert_cmpuint(t.out.media.peak,<,100);
            ++blue;
        }
        if (t.state==LILT_PRESENTATION_ENDED) break;
    }
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_ENDED);
    g_assert_cmpuint(red,>,0);
    g_assert_cmpuint(blue,>,0);
    g_assert_cmpuint(t.out.media.frames,==,48);
    g_assert_cmpuint(t.out.media.samples,==,f->total);
    g_assert_cmpuint(t.out.played_samples-played,==,f->total);
    g_assert_cmpint(t.horizon,==,length);
    g_assert_true(lilt_replay_seek(t.p,3000000,NULL));
    tick(&t);
    g_assert_cmpint(t.state,==,LILT_PRESENTATION_ENDED);
    g_assert_false(t.out.seeking);
    g_assert_cmpint(t.out.media.position_us,==,length);
    g_assert_true(lilt_replay_seek(t.p,500000,NULL));
    wait_seek(&t,500000,TRUE,FALSE);
    g_test_message("%s %s first=%ld us warm=%ld us end=%ld us rewind=%ld us "
                   "max_tick=%ld us %u samples replayed",split?"split":"mux",f->ext,
                   (long)prefix,(long)warm,(long)length,(long)rewind,(long)t.max_tick,f->total);
    lilt_replay_free(t.p);
}
static void mux(gconstpointer ptr) { exercise(ptr,FALSE); }
static void split(gconstpointer ptr) { exercise(ptr,TRUE); }

static void policy(void) {
    Source s=source(&mp4,FALSE,FALSE);
    LiltReplay *p=lilt_replay_new(mp4.video,FALSE,NULL);
    g_assert_nonnull(p);
    g_assert_false(lilt_replay_seek(p,-1,NULL));
    g_assert_false(lilt_replay_seek(p,60000001,NULL));
    g_assert_false(lilt_replay_append_bytes(p,FALSE,s.bytes,s.n,1,NULL));
    g_assert_false(lilt_replay_append_bytes(p,TRUE,s.bytes,0,1,NULL));
    guint8 b=0;
    g_assert_false(lilt_replay_append(p,FALSE,&b,4194305,NULL));
    g_assert_cmpuint(lilt_replay_capacity(p,FALSE),==,4194304);
    g_assert_true(lilt_replay_append(p,FALSE,&b,1,NULL));
    g_assert_true(lilt_replay_finish(p,FALSE,NULL));
    g_assert_false(lilt_replay_append(p,FALSE,&b,1,NULL));
    LiltReplayView view;
    for (int i=0;i<500;i++) {
        if (lilt_replay_tick(p,0,&view)==LILT_PRESENTATION_FAILED) break;
        g_usleep(2000);
    }
    g_assert_nonnull(view.media.error);
    g_assert_false(lilt_replay_range(p,NULL,NULL));
    lilt_replay_free(p);
    g_bytes_unref(s.bytes);
}
static void cancel(void) {
    for (int sealed=0;sealed<2;sealed++) {
        Source v=source(&webm,TRUE,FALSE),a=source(&webm,TRUE,TRUE);
        Test t={.p=lilt_replay_new_split(webm.video,webm.audio,0,NULL)};
        send_to(&t,&v,FALSE,sealed?v.n:17);
        send_to(&t,&a,TRUE,sealed?a.n:17);
        if (sealed) {
            g_assert_true(lilt_replay_finish(t.p,TRUE,NULL));
            g_assert_true(lilt_replay_finish(t.p,FALSE,NULL));
            for (int i=0;i<500 && t.state!=LILT_PRESENTATION_ENDED;i++) tick(&t);
            g_assert_cmpint(t.state,==,LILT_PRESENTATION_ENDED);
            g_assert_true(lilt_replay_restart(t.p,NULL));
        } else g_assert_true(lilt_replay_seek(t.p,1300000,NULL));
        tick(&t);
        g_assert_true(t.out.seeking);
        gint64 start=g_get_monotonic_time();
        lilt_replay_free(t.p);
        gint64 elapsed=g_get_monotonic_time()-start;
        g_assert_cmpint(elapsed,<,1500000);
        g_test_message("cancel %s: %ld us",sealed?"during replay retirement":"short prefix",
                       (long)elapsed);
        g_bytes_unref(v.bytes);g_bytes_unref(a.bytes);
    }
}
int main(int argc,char **argv) {
    if (argc!=3) return 2;
    mux_path=argv[1]; track_path=argv[2];
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/replay/policy",policy);
    g_test_add_data_func("/replay/mux/mp4",&mp4,mux);
    g_test_add_data_func("/replay/mux/webm",&webm,mux);
    g_test_add_data_func("/replay/split/mp4",&mp4,split);
    g_test_add_data_func("/replay/split/webm",&webm,split);
    g_test_add_func("/replay/cancel",cancel);
    return g_test_run();
}
