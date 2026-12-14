/* Local fixture clock. No GTK, X11, SDL, audio input or physical output. */
#include "split.h"
#include "../mse/mse.h"
#include <cairo.h>
#include <string.h>

typedef struct {
    const char *ext,*video,*audio;
    guint samples;
} Fixture;
static const Fixture mp4={"mp4","video/mp4; codecs=avc1.42c00a",
                          "audio/mp4; codecs=mp4a.40.2",48640};
static const Fixture webm={"webm","video/webm; codecs=vp9","audio/webm; codecs=opus",48000};

typedef struct {
    guint8 *data;
    gsize n,at,cut[3];
} Input;
static Input load(const Fixture *f,gboolean audio) {
    Input in={0};
    g_autofree char *name=g_strdup_printf("%s.%s",audio?"audio":"video",f->ext);
    gchar *data=NULL;
    g_assert_true(g_file_get_contents(name,&data,&in.n,NULL));
    in.data=(guint8 *)data;
    LiltMse *parser=lilt_mse_new(f->video,NULL);
    g_assert_nonnull(parser);
    for (gsize i=0;i<in.n && !in.cut[2];i++) {
        g_assert_true(lilt_mse_append(parser,in.data+i,1,NULL));
        guint seg=lilt_mse_segments(parser);
        if (seg && seg<=3 && !in.cut[seg-1]) in.cut[seg-1]=i+1;
    }
    g_assert_cmpuint(in.cut[0],>,17);
    g_assert_cmpuint(in.cut[1],>,in.cut[0]);
    g_assert_cmpuint(in.cut[2],>,in.cut[1]);
    g_assert_cmpuint(in.n,>,in.cut[2]);
    lilt_mse_free(parser);
    return in;
}

static void feed(LiltSplit *p,Input *in,gboolean audio,gsize end) {
    g_assert_cmpuint(end,>,in->at);
    g_assert_cmpuint(end,<=,in->n);
    g_assert_cmpuint(lilt_split_capacity(p,audio),>=,end-in->at);
    g_assert_true(lilt_split_append(p,audio,in->data+in->at,end-in->at,NULL));
    in->at=end;
}

static gboolean paint(const LiltPresentation *v) {
    g_assert_nonnull(v->pixels);
    g_assert_cmpuint(v->width,==,96);
    g_assert_cmpuint(v->height,==,64);
    g_assert_cmpuint(v->stride,==,384);
    cairo_surface_t *src=cairo_image_surface_create_for_data((guint8 *)v->pixels,
        CAIRO_FORMAT_RGB24,v->width,v->height,v->stride);
    cairo_surface_t *dst=cairo_image_surface_create(CAIRO_FORMAT_RGB24,192,128);
    cairo_t *cr=cairo_create(dst);
    cairo_scale(cr,2,2);
    cairo_set_source_surface(cr,src,0,0);
    cairo_paint(cr);
    g_assert_cmpint(cairo_status(cr),==,CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(dst);
    const guint8 *px=cairo_image_surface_get_data(dst)+64*cairo_image_surface_get_stride(dst)+96*4;
    gboolean blue=px[0]>210 && px[2]<30;
    if (!blue) g_assert_true(px[2]>210 && px[0]<30);
    cairo_destroy(cr);
    cairo_surface_destroy(dst);
    cairo_surface_destroy(src);
    return blue;
}
static void hold(LiltSplit *p,gint64 *now,LiltSplitPresentation old,LiltPresentationState state) {
    for (int i=0;i<3;i++) {
        LiltSplitPresentation o;
        *now+=33000;
        g_assert_cmpint(lilt_split_tick(p,*now,&o),==,state);
        g_assert_cmpint(o.media.position_us,==,old.media.position_us);
        g_assert_cmpint(o.audio_us,==,old.audio_us);
        g_assert_cmpint(o.video_us,==,old.video_us);
        g_assert_cmpuint(o.media.samples,==,old.media.samples);
        g_assert_cmpuint(o.media.frames,==,old.media.frames);
        g_assert_cmpuint(o.media.peak,==,0);
        g_usleep(1000);
    }
}

static void one(const Fixture *f,int shift) {
    Input v=load(f,FALSE),a=load(f,TRUE);
    GError *err=NULL;
    gint64 start=g_get_monotonic_time(),now=100000;
    LiltSplit *p=lilt_split_new(f->video,f->audio,shift,&err);
    g_assert_no_error(err);
    g_assert_nonnull(p);
    gint64 creation=g_get_monotonic_time()-start;
    feed(p,&v,FALSE,v.cut[1]);
    feed(p,&a,TRUE,17);
    int stage=0;
    gint64 vdelay=MAX(-shift,0),adelay=MAX(shift,0);
    gint64 first_rgb=-1,first_tone=-1,blue=-1,quiet=-1;
    gint64 stall_a=0,stall_v=0,max_tick=0,first_pair=-1;
    guint seen=0,peak=0,peak_sample_error=0,last_samples=0;
    LiltSplitPresentation o;
    for (int i=0;i<1200;i++) {
        now+=16000;
        gint64 t=g_get_monotonic_time();
        LiltPresentationState state=lilt_split_tick(p,now,&o);
        gint64 wall=g_get_monotonic_time();
        max_tick=MAX(max_tick,wall-t);
        LiltPresentation *m=&o.media;
        if (state==LILT_PRESENTATION_FAILED) g_error("%s",m->error);
        g_assert_cmpint(m->position_us,<=,m->buffered_until_us);
        if (!o.video_ended) g_assert_cmpint(o.video_us,==,MAX(0,m->position_us-vdelay));
        if (!o.audio_ended) g_assert_cmpint(o.audio_us,==,MAX(0,m->position_us-adelay));
        guint expected=(guint)(o.audio_us*24000/G_USEC_PER_SEC);
        guint delta=ABS((int)m->samples-(int)expected);
        peak_sample_error=MAX(peak_sample_error,delta);
        g_assert_cmpuint(delta,<=,2);
        if (m->pixels && seen!=m->frames) {
            seen=m->frames;
            g_assert_cmpint(m->frame_us,<=,m->position_us);
            if (paint(m)) {
                if (blue<0) blue=m->frame_us;
            } else {
                g_assert_cmpint(blue,<,0);
                if (first_rgb<0) first_rgb=m->frame_us;
            }
        }
        if (m->peak>500 && first_tone<0) first_tone=m->position_us;
        peak=MAX(peak,m->peak);
        if (o.audio_us>1000000 && m->samples>last_samples && m->peak<100 && quiet<0 &&
            state==LILT_PRESENTATION_PLAYING) quiet=m->position_us;
        last_samples=m->samples;
        if (first_rgb>=0 && first_tone>=0 && first_pair<0) first_pair=wall-start;
        if (!stage && o.need_audio && o.video_until_us>900000) {
            g_assert_cmpint(m->position_us,==,0);
            g_assert_null(m->pixels);
            g_assert_cmpuint(m->samples,==,0);
            feed(p,&a,TRUE,a.cut[0]);
            stage=1;
        } else if (stage==1 && state==LILT_PRESENTATION_STARVED && o.need_audio) {
            g_assert_cmpint(first_pair,>,0);
            g_assert_cmpuint(peak,>,1000);
            g_assert_cmpint(o.video_until_us,>,o.video_us);
            stall_a=m->position_us;
            hold(p,&now,o,state);
            lilt_split_pause(p,TRUE);
            feed(p,&a,TRUE,a.cut[2]);
            hold(p,&now,o,LILT_PRESENTATION_PAUSED);
            lilt_split_pause(p,FALSE);
            stage=2;
        } else if (stage==2 && state==LILT_PRESENTATION_STARVED && o.need_video &&
                   o.audio_until_us>o.audio_us+100000) {
            stall_v=m->position_us;
            /* With no audio interleaving, the VP9 muxer closes clusters
             * after 13 frames rather than the MP4 keyframe interval of 12. */
            guint count=f==&webm?26:24;
            g_assert_cmpuint(m->frames,==,count);
            g_assert_cmpint(paint(m),==,count>24);
            hold(p,&now,o,state);
            feed(p,&v,FALSE,v.cut[2]);
            stage=3;
        } else if (stage==3 && blue>=0 && quiet>=0 && m->position_us>stall_v+50000) {
            g_assert_cmpuint(m->frames,<,48);
            g_assert_cmpuint(m->samples,<,f->samples);
            g_assert_cmpuint(v.at,<,v.n);
            g_assert_cmpuint(a.at,<,a.n);
            feed(p,&v,FALSE,v.n);
            g_assert_true(lilt_split_finish(p,FALSE,&err));
            g_assert_cmpuint(lilt_split_capacity(p,FALSE),==,0);
            g_assert_false(lilt_split_append(p,FALSE,v.data,1,&err));
            g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CLOSED);
            g_clear_error(&err);
            feed(p,&a,TRUE,a.n);
            g_assert_true(lilt_split_finish(p,TRUE,&err));
            stage=4;
        }
        if (state==LILT_PRESENTATION_ENDED) { g_assert_cmpint(stage,==,4); stage=5; break; }
        g_usleep(1000);
    }
    g_assert_cmpint(stage,==,5);
    g_assert_cmpint(first_rgb,==,vdelay);
    g_assert_cmpint(first_tone,>=,adelay);
    g_assert_cmpint(first_tone,<=,adelay+48000);
    g_assert_cmpint(ABS(blue-vdelay-1000000),<,10000);
    g_assert_cmpint(ABS(quiet-adelay-1000000),<,70000);
    g_assert_cmpuint(o.media.frames,==,48);
    g_assert_cmpuint(o.media.samples,==,f->samples);
    g_assert_true(o.audio_ended && o.video_ended);
    g_test_message("%s %+d us | wall new=%ld pair=%ld tick_max=%ld | "
                   "freeze audio=%ld video=%ld | blue=%ld quiet=%ld | "
                   "%u pictures %u samples max_err=%u",f->ext,shift,
                   (long)creation,(long)first_pair,(long)max_tick,(long)stall_a,
                   (long)stall_v,(long)blue,(long)quiet,o.media.frames,o.media.samples,
                   peak_sample_error);
    lilt_split_free(p);
    g_free(v.data); g_free(a.data);
}
static void tracks(gconstpointer fixture) {
    const int shift[]={0,250000,-125000};
    for (guint i=0;i<G_N_ELEMENTS(shift);i++) one(fixture,shift[i]);
}

static void policy(void) {
    g_assert_null(lilt_split_new(mp4.video,webm.audio,0,NULL));
    g_assert_null(lilt_split_new(mp4.audio,mp4.video,0,NULL));
    g_assert_null(lilt_split_new("video/webm; codecs=\"vp9,opus\"",webm.audio,0,NULL));
    g_assert_null(lilt_split_new(webm.video,"audio/webm; codecs=vorbis",0,NULL));
    g_assert_null(lilt_split_new(mp4.video,mp4.audio,5000001,NULL));
    g_assert_null(lilt_split_new(mp4.video,mp4.audio,-5000001,NULL));
    g_assert_null(lilt_split_new(NULL,NULL,0,NULL));
    Input v=load(&mp4,FALSE);
    LiltSplit *p=lilt_split_new(mp4.video,mp4.audio,0,NULL);
    g_assert_nonnull(p);
    GError *err=NULL;
    g_assert_false(lilt_split_append(p,TRUE,v.data,4194305,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE);
    g_clear_error(&err);
    /* Assign a regular synthetic video to the wrong role. Framing is valid;
     * the isolated worker, not the MIME label, determines the actual role. */
    feed(p,&v,TRUE,v.n);
    g_assert_true(lilt_split_finish(p,TRUE,&err));
    LiltSplitPresentation o;
    for (int i=0;i<300;i++) {
        if (lilt_split_tick(p,0,&o)==LILT_PRESENTATION_FAILED) break;
        g_usleep(3000);
    }
    g_assert_nonnull(o.media.error);
    g_assert_null(o.media.pixels);
    g_assert_cmpuint(o.media.samples,==,0);
    lilt_split_free(p);
    g_free(v.data);
}

static void cancel(void) {
    Input v=load(&webm,FALSE),a=load(&webm,TRUE);
    LiltSplit *p=lilt_split_new(webm.video,webm.audio,0,NULL);
    g_assert_nonnull(p);
    feed(p,&v,FALSE,v.cut[1]); feed(p,&a,TRUE,13);
    LiltSplitPresentation o;
    for (int i=0;i<300;i++) {
        lilt_split_tick(p,0,&o);
        if (o.need_audio && o.video_until_us>0) break;
        g_usleep(3000);
    }
    g_assert_true(o.need_audio);
    g_assert_cmpint(o.video_until_us,>,0);
    lilt_split_pause(p,TRUE);
    gint64 t=g_get_monotonic_time();
    lilt_split_free(p);
    gint64 elapsed=g_get_monotonic_time()-t;
    g_assert_cmpint(elapsed,<,1500000);
    g_test_message("paused pair with 13 audio bytes reaped in %ld us",(long)elapsed);
    g_free(v.data); g_free(a.data);
}

int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/split/policy",policy);
    g_test_add_data_func("/split/mp4",&mp4,tracks);
    g_test_add_data_func("/split/webm",&webm,tracks);
    g_test_add_func("/split/cancel",cancel);
    return g_test_run();
}
