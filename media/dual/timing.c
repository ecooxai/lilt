/* Feed only project-generated fixtures to the real per-frame API and SDL's
 * dummy queue. Sample numbers refer to submitted PCM, not acoustic latency. */
#define LILT_REQUIRE_DUMMY 1
#include "dual.h"
#include "../inline_video.h"
#include "../speaker.h"
#ifndef LILT_MEDIA_ISOLATED
#error This test requires the isolated playback target
#endif

enum { STEP=1000, SLOTS=180 };
G_STATIC_ASSERT(LILT_PCM_BYTES==2*STEP);
typedef struct {
    int tone_start, tone_last, red, blue, frames;
    guint8 rgb[SLOTS][3], pcm[SLOTS][LILT_PCM_BYTES];
} Record;

static GBytes *load(const char *track,const char *fmt) {
    char *file=g_strdup_printf("%s.%s",track,fmt), *data=NULL;
    gsize n;
    g_assert_true(g_file_get_contents(file,&data,&n,NULL));
    g_free(file);
    return g_bytes_new_take(data,n);
}

static void verify_seek(Record *r,LiltVideo *v,int slot) {
    GError *err=NULL;
    LiltFrame f;
    guint8 block[LILT_PCM_BYTES];
    g_assert_cmpint(slot,>=,0);
    g_assert_cmpint(slot,<,r->frames);
    gint64 target=(gint64)slot*G_USEC_PER_SEC/24;
    g_assert_true(lilt_video_seek(v,target,&err));
    g_assert_cmpint(lilt_video_next(v,&f,&err),==,1);
    g_assert_no_error(err);
    g_assert_cmpint(f.pts_us,==,target);
    g_assert_cmpmem(f.pixels+32*f.stride+48*4,3,r->rgb[slot],3);
    g_assert_true(lilt_video_read_pcm(v,target,block));
    g_assert_cmpmem(block,sizeof block,r->pcm[slot],sizeof block);
}

static void timeline(GBytes *clip,const char *mime,guint32 dev,Record *r,int delta) {
    GError *err=NULL;
    g_autofree Record *rec=g_new0(Record,1);
    rec->tone_start=rec->tone_last=rec->red=rec->blue=-1;
    gint64 start=g_get_monotonic_time();
    LiltVideo *v=lilt_video_open(clip,mime,&err);
    g_assert_no_error(err);
    g_assert_nonnull(v);
    gint64 probe=g_get_monotonic_time(), image=0, pair=0;
    for (;;) {
        LiltFrame f;
        int rc=lilt_video_next(v,&f,&err);
        g_assert_no_error(err);
        g_assert_cmpint(rc,>=,0);
        if (!rc) break;
        int i=rec->frames++;
        if (!i) image=g_get_monotonic_time();
        g_assert_cmpint(i,<,SLOTS);
        g_assert_cmpint(f.width,==,96);
        g_assert_cmpint(f.height,==,64);
        g_assert_cmpint(f.pts_us,==,(gint64)i*G_USEC_PER_SEC/24);
        guint8 *pixel=rec->rgb[i], *block=rec->pcm[i];
        memcpy(pixel,f.pixels+32*f.stride+48*4,3);
        if (pixel[2]>210 && pixel[0]<30) {
            g_assert_cmpint(rec->blue,<,0);
            if (rec->red<0) rec->red=i;
        } else if (pixel[0]>210 && pixel[2]<30) {
            g_assert_cmpint(rec->red,>=,0);
            if (rec->blue<0) rec->blue=i;
        } else {
            g_assert_cmpint(rec->red,<,0);
            g_assert_cmpint(pixel[0]|pixel[1]|pixel[2],==,0);
        }
        g_assert_true(lilt_video_read_pcm(v,f.pts_us,block));
        g_assert_cmpint(output.QueueAudio(dev,block,LILT_PCM_BYTES),==,0);
        if (!i) pair=g_get_monotonic_time();
        g_assert_cmpuint(output.GetQueuedAudioSize(dev),==,LILT_PCM_BYTES);
        output.ClearQueuedAudio(dev);
        for (int j=0;j<STEP;j++) {
            int sample=(gint16)(block[2*j]|block[2*j+1]<<8);
            if (ABS(sample)>500) {
                if (rec->tone_start<0) rec->tone_start=i*STEP+j;
                rec->tone_last=i*STEP+j;
            }
        }
    }
    int delay_a=delta>0 ? delta*24/1000 : 0;
    int delay_v=delta<0 ? (-delta*24+500000)/1000000 : 0;
    g_assert_cmpint(rec->red,==,delay_v);
    g_assert_cmpint(rec->blue,==,delay_v+24);
    g_assert_cmpint(rec->frames,>=,delay_v+48);
    g_assert_cmpint(rec->tone_start,>=,delay_a);
    g_assert_cmpint(rec->tone_start,<,delay_a+STEP);
    g_assert_cmpint(rec->tone_last,>,delay_a+23000);
    g_assert_cmpint(rec->tone_last,<,delay_a+25500);
    if (!delta) {
        g_assert_cmpint(rec->frames,==,48);
        r->tone_start=rec->tone_start;
        r->tone_last=rec->tone_last;
    }
    g_assert_cmpint(rec->tone_start-r->tone_start,==,delay_a);
    g_assert_cmpint(rec->tone_last-r->tone_last,==,delay_a);
    g_test_message("%s offset=%+d us; %d frames, red=%d blue=%d; "
                   "SDL dummy samples [%d,%d]; wall us probe=%" G_GINT64_FORMAT
                   " first frame=%" G_GINT64_FORMAT " first pair=%" G_GINT64_FORMAT,
                   mime,delta,rec->frames,rec->red,rec->blue,rec->tone_start,
                   rec->tone_last,probe-start,image-start,pair-start);
    /* Test recomputed lead-in, after a seek, at the previous trailing edge
     * and with PCM re-enabled from the exact same presentation slot. */
    verify_seek(rec,v,rec->blue);
    verify_seek(rec,v,delay_a/STEP+5);
    verify_seek(rec,v,0);
    verify_seek(rec,v,rec->frames-1);
    verify_seek(rec,v,2);
    lilt_video_reset_pcm(v);
    guint8 pcm[LILT_PCM_BYTES];
    g_assert_true(lilt_video_read_pcm(v,2*G_USEC_PER_SEC/24,pcm));
    g_assert_cmpmem(pcm,sizeof pcm,rec->pcm[2],sizeof pcm);
    lilt_video_cancel(v);
    LiltFrame f;
    g_assert_cmpint(lilt_video_next(v,&f,&err),==,-1);
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_CANCELLED);
    g_clear_error(&err);
    g_assert_false(lilt_video_read_pcm(v,0,pcm));
    lilt_video_free(v);
}

static void check(gconstpointer ext) {
    const char *fmt=ext, *mime=!strcmp(fmt,"mp4")?"video/mp4":"video/webm";
    g_autoptr(GBytes) video=load("video",fmt);
    g_autoptr(GBytes) audio=load("audio",fmt);
    guint32 dev=lilt_speaker_open();
    g_assert_cmpuint(dev,!=,0);
    g_assert_cmpstr(output.GetCurrentAudioDriver(),==,"dummy");
    const int shifts[]={0,250000,-125000,5000000,-5000000};
    g_autofree Record *baseline=g_new0(Record,1);
    for (guint i=0;i<G_N_ELEMENTS(shifts);++i) {
        GError *err=NULL;
        g_autoptr(GBytes) clip=lilt_dual_mux(video,audio,mime,shifts[i],NULL,&err);
        g_assert_no_error(err);
        g_assert_nonnull(clip);
        timeline(clip,mime,dev,baseline,shifts[i]);
    }
    /* Exercise actual asynchronous consumption with a bounded queue. */
    guint8 silence[LILT_PCM_BYTES]={0};
    g_assert_cmpint(output.QueueAudio(dev,silence,sizeof silence),==,0);
    output.PauseAudioDevice(dev,0);
    for (int i=0;i<100 && output.GetQueuedAudioSize(dev);i++) g_usleep(5000);
    g_assert_cmpuint(output.GetQueuedAudioSize(dev),==,0);
    lilt_speaker_close(dev);
}
int main(int argc,char **argv) {
    g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    g_test_init(&argc,&argv,NULL);
    g_test_add_data_func("/dual/timing/mp4","mp4",check);
    g_test_add_data_func("/dual/timing/webm","webm",check);
    return g_test_run();
}
