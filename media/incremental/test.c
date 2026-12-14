/* White-box child lifetime checks, without exporting a process handle as API. */
#define LILT_REQUIRE_DUMMY 1
#include "progress.c"
#include "../speaker.h"
#include <cairo.h>

typedef struct {
    const char *name,*type;
} Fixture;
static const Fixture mp4={"segments.mp4","video/mp4"},webm={"segments.webm","video/webm"};

typedef struct {
    guint red,blue,samples,events,peak;
    gint64 first_rgb,first_audio,blue_pts,quiet_pts,started;
    gboolean silence;
    GChecksum *hash;
    guint32 device;
} Seen;

static guint8 *contents(const Fixture *f,gsize *n) {
    char *bytes=NULL;
    g_assert_true(g_file_get_contents(f->name,&bytes,n,NULL));
    return (guint8 *)bytes;
}

/* Exercise the actual Cairo pixel format by painting each frame, rather than
 * testing only codec status or byte lengths. No display capture. */
static void paint(Seen *s,LiltProgressEvent e) {
    g_assert_cmpuint(e.width,==,96);
    g_assert_cmpuint(e.height,==,64);
    cairo_surface_t *src=cairo_image_surface_create_for_data((guint8 *)e.data,
        CAIRO_FORMAT_RGB24,e.width,e.height,e.width*4);
    cairo_surface_t *dst=cairo_image_surface_create(CAIRO_FORMAT_RGB24,96,64);
    cairo_t *cr=cairo_create(dst);
    cairo_set_source_surface(cr,src,0,0);
    cairo_paint(cr);
    g_assert_cmpint(cairo_status(cr),==,CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(dst);
    const guint8 *rgb=cairo_image_surface_get_data(dst)+32*cairo_image_surface_get_stride(dst)+48*4;
    if (rgb[2]>210 && rgb[0]<30) {
        g_assert_cmpuint(s->blue,==,0);
        ++s->red;
    } else {
        g_assert_cmpuint(rgb[0],>,210);
        g_assert_cmpuint(rgb[2],<,30);
        if (!s->blue) s->blue_pts=e.pts_us;
        ++s->blue;
    }
    cairo_destroy(cr);
    cairo_surface_destroy(dst);
    cairo_surface_destroy(src);
    if (!s->first_rgb) s->first_rgb=g_get_monotonic_time()-s->started;
}

static void listen_dummy(Seen *s,LiltProgressEvent e) {
    g_assert_cmpuint(e.size,==,e.samples*2);
    g_assert_cmpuint(s->device,>,0);
    g_assert_cmpstr(output.GetCurrentAudioDriver(),==,"dummy");
    g_assert_cmpint(output.QueueAudio(s->device,e.data,e.size),==,0);
    g_assert_cmpuint(output.GetQueuedAudioSize(s->device),==,e.size);
    output.ClearQueuedAudio(s->device);
    guint peak=0;
    for (gsize i=0;i<e.size;i+=2) {
        int val=(gint16)(e.data[i]|e.data[i+1]<<8);
        if ((guint)ABS(val)>peak) peak=ABS(val);
    }
    s->peak=MAX(s->peak,peak);
    if (e.pts_us>1000000 && peak<100 && !s->silence) {
        s->silence=TRUE;
        s->quiet_pts=e.pts_us;
    }
    s->samples+=e.samples;
    if (!s->first_audio) s->first_audio=g_get_monotonic_time()-s->started;
}

static LiltProgressStatus drain(LiltProgress *p,Seen *s) {
    for (int i=0;i<1000;i++) {
        LiltProgressEvent e;
        GError *err=NULL;
        LiltProgressStatus rc=lilt_progress_next(p,&e,1500,&err);
        g_assert_no_error(err);
        if (rc!=LILT_PROGRESS_FRAME && rc!=LILT_PROGRESS_PCM) return rc;
        ++s->events;
        if (s->hash) {
            g_checksum_update(s->hash,(const guint8 *)&e.pts_us,sizeof e.pts_us);
            g_checksum_update(s->hash,e.data,e.size);
        }
        if (rc==LILT_PROGRESS_FRAME) paint(s,e);
        else listen_dummy(s,e);
    }
    g_assert_not_reached();
}

static void verify(gconstpointer data) {
    const Fixture *f=data;
    GError *err=NULL;
    gsize n;
    g_autofree guint8 *b=contents(f,&n);
    LiltMse *parser=lilt_mse_new(f->type,&err);
    gsize cuts[3]={0};
    for (gsize i=0;i<n && !cuts[2];i++) {
        g_assert_true(lilt_mse_append(parser,b+i,1,&err));
        guint seg=lilt_mse_segments(parser);
        if (seg && !cuts[seg-1]) cuts[seg-1]=i+1;
    }
    lilt_mse_free(parser);
    g_assert_cmpuint(cuts[2],>,cuts[1]);
    g_assert_cmpuint(cuts[2],<,n);
    guint32 device=lilt_speaker_open();
    g_assert_cmpuint(device,>,0);
    g_autoptr(GChecksum) live=g_checksum_new(G_CHECKSUM_SHA256);
    g_autoptr(GChecksum) reference=g_checksum_new(G_CHECKSUM_SHA256);
    Seen s={.device=device,.started=g_get_monotonic_time(),.hash=live};
    LiltProgress *p=lilt_progress_new(f->type,TRUE,&err);
    g_assert_no_error(err);
    g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_NEED_BYTES);
    g_assert_true(lilt_progress_append(p,b,17,&err));
    g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_NEED_BYTES);
    g_assert_false(lilt_progress_finish(p,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_PARTIAL_INPUT);
    g_clear_error(&err);
    gsize previous=17;
    for (int i=0;i<3;i++) {
        guint before=s.events;
        g_assert_true(lilt_progress_append(p,b+previous,cuts[i]-previous,&err));
        if (i==1) {
            lilt_progress_pause(p,TRUE);
            g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_PAUSED);
            g_usleep(15000);
            g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_PAUSED);
            g_assert_cmpuint(s.events,==,before);
            g_assert_cmpuint(p->sent,==,previous);
            lilt_progress_pause(p,FALSE);
        }
        g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_NEED_BYTES);
        g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_NEED_BYTES);
        g_test_message("%s segment %d (%zu/%zu bytes) red=%u blue=%u PCM=%u peak=%u",
                       f->type,i+1,cuts[i],n,s.red,s.blue,s.samples,s.peak);
        g_assert_cmpuint(s.events,>,before);
        g_assert_cmpuint(s.red,>,0);
        g_assert_cmpuint(s.peak,>,1000);
        previous=cuts[i];
    }
    g_assert_cmpuint(s.blue,>,0);
    g_assert_true(lilt_progress_append(p,b+previous,n-previous,&err));
    g_assert_true(lilt_progress_finish(p,&err));
    g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_END);
    g_assert_cmpint(drain(p,&s),==,LILT_PROGRESS_END);
    g_assert_cmpuint(s.red,==,24);
    g_assert_cmpuint(s.blue,==,24);
    g_assert_cmpuint(s.samples,>=,47000);
    g_assert_cmpuint(s.samples,<,50000);
    g_assert_true(s.silence);
    g_assert_cmpint(ABS(s.blue_pts-s.quiet_pts),<,100000);
    g_assert_false(lilt_progress_append(p,b,1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CLOSED);
    g_clear_error(&err);
    g_test_message("%s first Cairo paint=%" G_GINT64_FORMAT " us, SDL dummy=%" G_GINT64_FORMAT
                   " us; final %u frames %u samples; blue=%" G_GINT64_FORMAT
                   " us quiet=%" G_GINT64_FORMAT " us",f->type,s.first_rgb,s.first_audio,
                   s.red+s.blue,s.samples,s.blue_pts,s.quiet_pts);
    lilt_progress_free(p);
    Seen baseline={.device=device,.started=g_get_monotonic_time(),.hash=reference};
    p=lilt_progress_new(f->type,TRUE,&err);
    g_assert_true(lilt_progress_append(p,b,n,&err));
    g_assert_true(lilt_progress_finish(p,&err));
    g_assert_cmpint(drain(p,&baseline),==,LILT_PROGRESS_END);
    g_assert_cmpstr(g_checksum_get_string(live),==,g_checksum_get_string(reference));
    lilt_progress_free(p);
    lilt_speaker_close(device);
}

static void close_early(gconstpointer data) {
    const Fixture *f=data;
    gsize n;
    g_autofree guint8 *b=contents(f,&n);
    for (int i=0;i<2;i++) {
        GError *err=NULL;
        LiltProgress *p=lilt_progress_new(f->type,FALSE,&err);
        g_assert_no_error(err);
        GSubprocess *child=g_object_ref(p->worker);
        g_assert_true(lilt_progress_append(p,b,i?n:17,&err));
        LiltProgressEvent e;
        g_assert_cmpint(lilt_progress_next(p,&e,1500,&err),==,
                        i?LILT_PROGRESS_FRAME:LILT_PROGRESS_NEED_BYTES);
        if (i) lilt_progress_pause(p,TRUE);
        gint64 t=g_get_monotonic_time();
        lilt_progress_free(p);
        g_assert_true(g_subprocess_get_if_signaled(child)||g_subprocess_get_if_exited(child));
        g_test_message("%s %s reaped in %" G_GINT64_FORMAT " us",f->type,
                       i?"paused":"starved",g_get_monotonic_time()-t);
        g_object_unref(child);
    }
}
static void pressure(void) {
    const Fixture f={"large.mp4","video/mp4"};
    gsize n;
    g_autofree guint8 *b=contents(&f,&n);
    g_assert_cmpuint(n,>,LP_QUEUE);
    GError *err=NULL;
    LiltProgress *p=lilt_progress_new(f.type,FALSE,&err);
    g_assert_no_error(err);
    g_assert_true(lilt_progress_append(p,b,LP_QUEUE,&err));
    g_assert_cmpuint(lilt_progress_capacity(p),==,0);
    g_assert_false(lilt_progress_append(p,b+LP_QUEUE,1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_WOULD_BLOCK);
    g_clear_error(&err);
    gsize pos=LP_QUEUE;
    guint count=0,stalls=0;
    for (int i=0;i<256;i++) {
        LiltProgressEvent e;
        LiltProgressStatus rc=lilt_progress_next(p,&e,1500,&err);
        g_assert_no_error(err);
        if (rc==LILT_PROGRESS_END) break;
        if (rc==LILT_PROGRESS_NEED_BYTES) {
            ++stalls;
            g_assert_cmpuint(pos,<,n);
        } else {
            g_assert_cmpint(rc,==,LILT_PROGRESS_FRAME);
            g_assert_cmpuint(e.width,==,320);
            g_assert_cmpuint(e.height,==,180);
            ++count;
        }
        if (pos<n && lilt_progress_capacity(p)) {
            gsize k=MIN(MIN(lilt_progress_capacity(p),n-pos),(gsize)17857);
            g_assert_true(lilt_progress_append(p,b+pos,k,&err));
            pos+=k;
            if (pos==n) g_assert_true(lilt_progress_finish(p,&err));
        }
    }
    g_assert_true(p->ended);
    g_assert_cmpuint(count,==,48);
    g_assert_cmpuint(p->samples,==,0);
    g_assert_cmpuint(p->sent,==,n);
    g_test_message("%zu input bytes through %u-byte ring, %u frames, no PCM, %u stalls",
                   n,LP_QUEUE,count,stalls);
    lilt_progress_free(p);
}
static void policy(void) {
    GError *err=NULL;
    g_assert_null(lilt_progress_new("text/html",FALSE,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED);
    g_clear_error(&err);
    LiltProgress *p=lilt_progress_new("video/mp4",FALSE,&err);
    g_assert_no_error(err);
    guint8 b=0;
    g_assert_cmpuint(lilt_progress_capacity(p),==,LP_QUEUE);
    g_assert_false(lilt_progress_append(p,&b,LP_QUEUE+1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_WOULD_BLOCK);
    g_clear_error(&err);
    g_assert_false(lilt_progress_append(p,&b,LP_INPUT+1,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE);
    g_clear_error(&err);
    g_assert_cmpuint(lilt_progress_capacity(p),==,LP_QUEUE);
    lilt_progress_free(p);
}

int main(int argc,char **argv) {
    g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/progress/policy",policy);
    g_test_add_data_func("/progress/mp4",&mp4,verify);
    g_test_add_data_func("/progress/webm",&webm,verify);
    g_test_add_data_func("/progress/close-mp4",&mp4,close_early);
    g_test_add_data_func("/progress/close-webm",&webm,close_early);
    g_test_add_func("/progress/pressure",pressure);
    return g_test_run();
}
