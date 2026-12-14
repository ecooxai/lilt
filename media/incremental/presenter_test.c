#include "presenter.h"
#include "../mse/mse.h"
#include <cairo.h>
#include <string.h>

typedef struct { const char *name,*mime; guint samples; } Fixture;
static const Fixture mp4={"segments.mp4","video/mp4",48640};
static const Fixture webm={"segments.webm","video/webm",48000};

static guint8 *read_clip(const Fixture *f,gsize *n) {
    gchar *data=NULL;
    g_assert_true(g_file_get_contents(f->name,&data,n,NULL));
    return (guint8 *)data;
}

static void boundaries(const Fixture *f,const guint8 *data,gsize n,gsize cuts[3]) {
    LiltMse *m=lilt_mse_new(f->mime,NULL);
    g_assert_nonnull(m);
    for (gsize i=0;i<n && !cuts[2];i++) {
        g_assert_true(lilt_mse_append(m,data+i,1,NULL));
        guint segments=lilt_mse_segments(m);
        if (segments && segments<=3 && !cuts[segments-1]) cuts[segments-1]=i+1;
    }
    g_assert_cmpuint(cuts[0],>,17);
    g_assert_cmpuint(cuts[1],>,cuts[0]);
    g_assert_cmpuint(cuts[2],>,cuts[1]);
    g_assert_cmpuint(cuts[2],<,n);
    lilt_mse_free(m);
}

/* Copy to a separate CPU surface exactly as a UI drawing routine would.
 * Do not keep pointers to the borrowed source across ticks. */
static gboolean blue(const LiltPresentation *o) {
    g_assert_nonnull(o->pixels);
    g_assert_cmpuint(o->width,==,96);
    g_assert_cmpuint(o->height,==,64);
    g_assert_cmpuint(o->stride,==,384);
    cairo_surface_t *src=cairo_image_surface_create_for_data((guint8 *)o->pixels,
        CAIRO_FORMAT_RGB24,o->width,o->height,o->stride);
    cairo_surface_t *dst=cairo_image_surface_create(CAIRO_FORMAT_RGB24,192,128);
    cairo_t *cr=cairo_create(dst);
    cairo_scale(cr,2,2);
    cairo_set_source_surface(cr,src,0,0);
    cairo_paint(cr);
    g_assert_cmpint(cairo_status(cr),==,CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(dst);
    const guint8 *p=cairo_image_surface_get_data(dst)+64*cairo_image_surface_get_stride(dst)+96*4;
    gboolean result=p[0]>210 && p[2]<30;
    if (!result) g_assert_true(p[2]>210 && p[0]<30);
    cairo_destroy(cr);
    cairo_surface_destroy(dst);
    cairo_surface_destroy(src);
    return result;
}

static void hold(LiltPresenter *p,const LiltPresentation *old,LiltPresentationState state) {
    for (int i=0;i<4;i++) {
        LiltPresentation o;
        g_usleep(18000);
        g_assert_cmpint(lilt_presenter_tick(p,0,&o),==,state);
        g_assert_cmpint(o.position_us,==,old->position_us);
        g_assert_cmpint(o.frame_us,==,old->frame_us);
        g_assert_cmpuint(o.samples,==,old->samples);
        g_assert_cmpuint(o.frames,==,old->frames);
        g_assert_cmpuint(o.peak,==,0);
        if (o.pixels) g_assert_false(blue(&o));
    }
}

static void run_clock(gconstpointer user) {
    const Fixture *f=user;
    gsize n,cuts[3]={0};
    g_autofree guint8 *bytes=read_clip(f,&n);
    boundaries(f,bytes,n,cuts);
    GError *err=NULL;
    gint64 start=g_get_monotonic_time();
    LiltPresenter *p=lilt_presenter_new(f->mime,TRUE,&err);
    gint64 new_us=g_get_monotonic_time()-start;
    g_assert_no_error(err);
    g_assert_nonnull(p);
    g_assert_true(lilt_presenter_append(p,bytes,17,&err));
    LiltPresentation o;
    guint stage=0,peak=0,shown=0,queued=0,ahead=0;
    gint64 previous=0,max_tick=0,red_at=-1,blue_at=-1,wait_at=-1;
    gboolean quiet=FALSE,ended=FALSE;
    for (int i=0;i<320;i++) {
        gint64 before=g_get_monotonic_time();
        LiltPresentationState s=lilt_presenter_tick(p,0,&o);
        gint64 wall=g_get_monotonic_time();
        max_tick=MAX(max_tick,wall-before);
        if (s==LILT_PRESENTATION_FAILED) g_error("%s",o.error);
        g_assert_null(o.error);
        g_assert_cmpint(o.position_us,>=,previous);
        g_assert_cmpint(o.position_us,<=,o.buffered_until_us);
        g_assert_cmpint(o.frame_us,<=,o.position_us);
        g_assert_cmpuint(o.queued_frames,<=,48);
        g_assert_cmpuint(o.queued_samples,<=,48000);
        previous=o.position_us;
        queued=MAX(queued,o.queued_frames);
        ahead=MAX(ahead,o.queued_samples);
        peak=MAX(peak,o.peak);
        if (o.pixels && shown!=o.frames) {
            shown=o.frames;
            if (blue(&o)) {
                if (blue_at<0) blue_at=o.frame_us;
                if (o.position_us>1200000 && o.peak<100) quiet=TRUE;
            } else if (red_at<0) red_at=wall-start;
        }
        if (stage==0 && s==LILT_PRESENTATION_STARVED) {
            g_assert_true(o.need_bytes);
            g_assert_cmpint(o.position_us,==,0);
            g_assert_null(o.pixels);
            g_assert_true(lilt_presenter_append(p,bytes+17,cuts[0]-17,&err));
            stage=1;
        } else if (stage==1 && o.position_us>=150000 && o.pixels) {
            g_assert_false(blue(&o));
            g_assert_cmpuint(peak,>,1000);
            g_assert_cmpuint(o.samples,>,0);
            lilt_presenter_pause(p,TRUE);
            g_assert_true(lilt_presenter_append(p,bytes+cuts[0],cuts[1]-cuts[0],&err));
            hold(p,&o,LILT_PRESENTATION_PAUSED);
            lilt_presenter_pause(p,FALSE);
            LiltPresentation resume;
            g_assert_cmpint(lilt_presenter_tick(p,0,&resume),==,LILT_PRESENTATION_PLAYING);
            g_assert_cmpint(resume.position_us,==,o.position_us);
            stage=2;
        } else if (stage==2 && s==LILT_PRESENTATION_STARVED) {
            g_assert_true(o.need_bytes);
            g_assert_cmpuint(o.frames,==,24);
            g_assert_false(blue(&o));
            wait_at=o.position_us;
            hold(p,&o,LILT_PRESENTATION_STARVED);
            g_assert_true(lilt_presenter_append(p,bytes+cuts[1],cuts[2]-cuts[1],&err));
            stage=3;
        } else if (stage==3 && blue_at>=0 && quiet) {
            g_assert_cmpuint(o.frames,>,24);
            g_assert_cmpuint(o.frames,<,48);
            g_assert_true(lilt_presenter_append(p,bytes+cuts[2],n-cuts[2],&err));
            g_assert_true(lilt_presenter_finish(p,&err));
            g_assert_cmpuint(lilt_presenter_capacity(p),==,0);
            g_assert_false(lilt_presenter_append(p,bytes,1,&err));
            g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CLOSED);
            g_clear_error(&err);
            stage=4;
        } else if (s==LILT_PRESENTATION_ENDED) {
            ended=TRUE;
            break;
        }
        g_usleep(16667);
    }
    g_assert_true(ended);
    g_assert_cmpuint(stage,==,4);
    g_assert_cmpuint(o.frames,==,48);
    g_assert_cmpuint(o.samples,==,f->samples);
    g_assert_cmpuint(o.queued_frames,==,0);
    g_assert_cmpuint(o.queued_samples,==,0);
    g_assert_cmpint(blue_at,>,990000);
    g_assert_cmpint(blue_at,<,1060000);
    g_assert_cmpint(o.position_us,>,1980000);
    g_assert_cmpint(o.position_us,<,2100000);
    g_assert_true(blue(&o));
    g_test_message("%s new=%" G_GINT64_FORMAT "us max tick=%" G_GINT64_FORMAT
        "us wall red=%" G_GINT64_FORMAT "us hold=%" G_GINT64_FORMAT "us blue PTS=%"
        G_GINT64_FORMAT "us end=%" G_GINT64_FORMAT "us %u frames %u samples peak=%u "
        "queues=%u/%u",f->mime,new_us,max_tick,red_at,wait_at,blue_at,o.position_us,
        o.frames,o.samples,peak,queued,ahead);
    lilt_presenter_free(p);
}

static void cancel(void) {
    const Fixture f={"large.mp4","video/mp4",0};
    gsize n;
    g_autofree guint8 *bytes=read_clip(&f,&n);
    g_assert_cmpuint(n,>,131072);
    for (int i=0;i<3;i++) {
        LiltPresenter *p=lilt_presenter_new(f.mime,FALSE,NULL);
        g_assert_nonnull(p);
        if (i==0) {
            g_assert_true(lilt_presenter_append(p,bytes,13,NULL));
        } else {
            lilt_presenter_pause(p,TRUE);
            gsize cap=lilt_presenter_capacity(p);
            g_assert_cmpuint(cap,==,131072);
            g_assert_true(lilt_presenter_append(p,bytes,cap,NULL));
            GError *err=NULL;
            g_assert_false(lilt_presenter_append(p,bytes+cap,1,&err));
            g_assert_error(err,G_IO_ERROR,G_IO_ERROR_WOULD_BLOCK);
            g_clear_error(&err);
            if (i==2) lilt_presenter_pause(p,FALSE);
        }
        LiltPresentation o;
        for (int j=0;j<100;j++) {
            LiltPresentationState s=lilt_presenter_tick(p,10000,&o);
            g_assert_cmpint(s,!=,LILT_PRESENTATION_FAILED);
            if ((!i && s==LILT_PRESENTATION_STARVED) || (i==1 && s==LILT_PRESENTATION_PAUSED)
                || (i==2 && o.queued_frames>3)) break;
            g_usleep(2000);
        }
        if (!i) g_assert_true(o.need_bytes);
        if (i==2) g_assert_cmpuint(o.queued_frames,>,3);
        gint64 start=g_get_monotonic_time();
        lilt_presenter_free(p);
        gint64 us=g_get_monotonic_time()-start;
        g_assert_cmpint(us,<,1500000);
        g_test_message("cancel %s in %" G_GINT64_FORMAT "us",
                       i==0?"13-byte prefix":i==1?"paused at capacity":"queued video",us);
    }
}

static void muted(void) {
    const Fixture f={"large.mp4","video/mp4",0};
    gsize n,pos=0;
    g_autofree guint8 *bytes=read_clip(&f,&n);
    LiltPresenter *p=lilt_presenter_new(f.mime,FALSE,NULL);
    g_assert_nonnull(p);
    gboolean sealed=FALSE,ended=FALSE;
    LiltPresentation o;
    for (int i=0;i<1000;i++) {
        gsize cap=lilt_presenter_capacity(p);
        if (cap && pos<n) {
            gsize k=MIN(cap,n-pos);
            g_assert_true(lilt_presenter_append(p,bytes+pos,k,NULL));
            pos+=k;
        }
        if (!sealed && pos==n) {
            g_assert_true(lilt_presenter_finish(p,NULL));
            sealed=TRUE;
        }
        LiltPresentationState s=lilt_presenter_tick(p,50000+(gint64)i*20000,&o);
        g_assert_cmpint(s,!=,LILT_PRESENTATION_FAILED);
        g_assert_cmpuint(o.samples,==,0);
        g_assert_cmpuint(o.queued_samples,==,0);
        if (s==LILT_PRESENTATION_ENDED) { ended=TRUE; break; }
        g_usleep(2000);
    }
    g_assert_true(ended);
    g_assert_cmpuint(o.frames,==,48);
    g_assert_cmpuint(o.width,==,320);
    g_assert_cmpuint(o.height,==,180);
    g_test_message("%zu bytes, supplied clock, %u silent frames",n,o.frames);
    lilt_presenter_free(p);
}

static void partial(void) {
    GError *err=NULL;
    g_assert_null(lilt_presenter_new("text/html",FALSE,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED);
    g_clear_error(&err);
    gsize n;
    g_autofree guint8 *bytes=read_clip(&mp4,&n);
    LiltPresenter *p=lilt_presenter_new(mp4.mime,FALSE,&err);
    g_assert_true(lilt_presenter_append(p,bytes,17,&err));
    g_assert_true(lilt_presenter_finish(p,&err));
    LiltPresentation o;
    for (int i=0;i<150;i++) {
        if (lilt_presenter_tick(p,0,&o)==LILT_PRESENTATION_FAILED) break;
        g_usleep(5000);
    }
    g_assert_nonnull(o.error);
    g_assert_null(o.pixels);
    lilt_presenter_free(p);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_data_func("/presentation/mp4",&mp4,run_clock);
    g_test_add_data_func("/presentation/webm",&webm,run_clock);
    g_test_add_func("/presentation/cancel",cancel);
    g_test_add_func("/presentation/muted",muted);
    g_test_add_func("/presentation/partial",partial);
    return g_test_run();
}
