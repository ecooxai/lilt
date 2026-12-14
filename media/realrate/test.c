/* Linux private decoded-buffer test. No frame grab, display or devices. */
#include "../replay/replay.h"
#include "../mse/mse.h"
#include "../timeline/timeline.h"
#include <string.h>

enum { W=1280,H=720,FPS=24,COUNT=6*FPS,STRIDE=W*4,BLOCK=8192 };
static const char mime[]="video/webm;codecs=\"vp9,opus\"";
typedef struct {
    GBytes *owner;
    gsize cut[3];
    gint64 horizon[3];
} Pattern;
typedef struct {
    LiltReplay *p;
    LiltReplayView out;
    LiltPresentationState state;
    gint64 max_tick;
    guint calls,max_queue;
    gsize sent;
} Session;

static Pattern fixture(void) {
    Pattern f={0};
    gsize n;
    gchar *data;
    g_assert_true(g_file_get_contents("pattern.webm",&data,&n,NULL));
    g_assert_true(n>600000 && n<4*1024*1024);
    f.owner=g_bytes_new_take(data,n);
    const guint8 *raw=g_bytes_get_data(f.owner,NULL);
    LiltMse *m=lilt_mse_new(mime,NULL);
    g_assert_nonnull(m);
    guint completed=0;
    for (gsize at=0;at<n;) {
        gsize add=MIN(n-at,(gsize)BLOCK);
        g_assert_true(lilt_mse_append(m,raw+at,add,NULL));
        at+=add;
        guint visible=lilt_mse_segments(m);
        if (visible==completed || f.cut[1]) continue;
        completed=visible;
        LiltTimeline t;
        g_assert_true(lilt_timeline_scan(raw,at,&t));
        if (!t.buffered.count) continue;
        gint64 end=t.buffered.ranges[0].end_us;
        if (completed<=3 || completed==9) g_print("cluster %u: %zu bytes to %"G_GINT64_FORMAT" us\n",completed,at,end);
        if (end>=1300000 && !f.cut[0]) f.cut[0]=at;
        if (end>=4250000) f.cut[1]=at;
    }
    f.cut[2]=n;
    g_print("captured %u clusters; stops=%zu/%zu/%zu bytes\n",lilt_mse_segments(m),f.cut[0],f.cut[1],n);
    g_assert_true(f.cut[0]>131072 && f.cut[0]<f.cut[1] && f.cut[1]<n);
    GBytes *sealed=lilt_mse_end(m,NULL);
    g_assert_true(sealed && g_bytes_equal(sealed,f.owner));
    g_print("1280x720 VP9/Opus: %zu B, %.3f Mb/s including container, %u clusters\n",
            n,n*8.0/6000000,lilt_mse_segments(m));
    g_bytes_unref(sealed);
    lilt_mse_free(m);
    for (guint i=0;i<3;i++) {
        LiltTimeline t;
        g_assert_true(lilt_timeline_scan(raw,f.cut[i],&t));
        g_assert_true(t.tracks==3 && t.buffered.count==1);
        f.horizon[i]=t.buffered.ranges[0].end_us;
    }
    g_assert_true(f.horizon[0]>1000000 && f.horizon[1]>4000000 && f.horizon[1]<5500000);
    return f;
}
static Session start(void) {
    Session s={.p=lilt_replay_new(mime,TRUE,NULL)};
    g_assert_nonnull(s.p);
    return s;
}
static void feed(Session *s,const Pattern *f,guint stage) {
    g_assert_true(stage<3 && f->cut[stage]>s->sent);
    while (s->sent<f->cut[stage]) {
        gsize n=MIN(f->cut[stage]-s->sent,(gsize)BLOCK);
        g_assert_true(lilt_replay_append_bytes(s->p,FALSE,f->owner,s->sent,n,NULL));
        s->sent+=n;
    }
    if (stage==2) g_assert_true(lilt_replay_finish(s->p,FALSE,NULL));
}
static void tick(Session *s) {
    gint64 t=g_get_monotonic_time();
    s->state=lilt_replay_tick(s->p,t,&s->out);
    s->calls++;
    gint64 elapsed=g_get_monotonic_time()-t;
    s->max_tick=MAX(s->max_tick,elapsed);
    if (s->state==LILT_PRESENTATION_FAILED) g_error("Presentation: %s",s->out.media.error);
    LiltPresentation *m=&s->out.media;
    g_assert_cmpint(m->frame_us,<=,m->position_us);
    g_assert_cmpuint(m->queued_frames,<=,12*1024*1024/(STRIDE*H));
    s->max_queue=MAX(s->max_queue,m->queued_frames);
}
static guint marker(const LiltPresentation *m) {
    g_assert_true(m->pixels && m->width==W && m->height==H && m->stride==STRIDE);
    const guint8 *p=m->pixels+H/2*STRIDE+W/2*4;
    int c=p[2]>190?0:p[1]>190?1:p[0]>190?2:-1;
    g_assert_cmpint(c,>=,0);
    for (int i=0;i<3;i++) if (i!=2-c) g_assert_cmpint(p[i],<,70);
    return (guint)c;
}
static void realtime(const Pattern *f) {
    Session s=start();
    guint distinct=0,colors[3]={0},tone[3]={0},last=0,changed=0;
    guint32 previous_hash=0;
    gint64 first=0,begin=g_get_monotonic_time(),next=begin,prior=0;
    const LiltPresentation *m=&s.out.media;
    for (guint stage=0;stage<3;stage++) {
        feed(&s,f,stage);
        for (;;) {
            gint64 wait=next-g_get_monotonic_time();
            if (wait>0) g_usleep(wait);
            gint64 now=g_get_monotonic_time();
            g_assert_cmpint(now-begin,<,14000000);
            next=MAX(next+16000,now+1000);
            tick(&s);
            g_assert_cmpint(m->position_us,>=,prior);
            prior=m->position_us;
            if (m->pixels && m->frames!=last) {
                if (!first) first=now;
                g_assert_cmpuint(m->frames,>,last);
                guint c=marker(m);
                g_assert_cmpuint(c,==,(m->frames-1)/(2*FPS));
                gint64 expected=7000+(m->frames-1)*1000000LL/FPS;
                g_assert_cmpint(ABS(m->frame_us-expected),<,2000);
                /* Sample the moving chart outside the static marker. */
                guint32 hash=0;
                for (guint y=12;y<H-12;y+=23)
                    for (guint x=10;x<540;x+=19)
                        hash=hash*33u+m->pixels[y*STRIDE+4*x+1];
                changed+=hash!=previous_hash;
                previous_hash=hash;
                colors[c]++;
                distinct++;
                last=m->frames;
            }
            int slot=(int)(m->position_us/2000000);
            gint64 within=m->position_us%2000000;
            if (slot<3 && within>250000 && within<1750000)
                tone[slot]=MAX(tone[slot],m->peak);
            if ((stage<2 && s.state==LILT_PRESENTATION_STARVED &&
                 m->position_us>f->horizon[stage]-100000) ||
                (stage==2 && s.state==LILT_PRESENTATION_ENDED)) break;
        }
        g_print("part %u: %zu bytes, range end %"G_GINT64_FORMAT" us, clock %"G_GINT64_FORMAT
                " us, frames=%u viewed=%u samples=%u\n",stage+1,s.sent,f->horizon[stage],
                m->position_us,m->frames,distinct,m->samples);
        g_assert_cmpint(ABS(f->horizon[stage]-m->position_us),<,100000);
        if (!stage) g_assert_true(m->samples>22500 && m->frames>22 && tone[0]>1000);
    }
    gint64 elapsed=g_get_monotonic_time()-first;
    g_print("wall: first=%"G_GINT64_FORMAT"us then %.3fs, distinct=%.2ffps, "
            "markers=%u/%u/%u, changed=%u, peak=%u/%u/%u; %u ticks max=%"G_GINT64_FORMAT
            "us, queued at most %u frames\n",first-begin,elapsed/1e6,distinct*1e6/elapsed,
            colors[0],colors[1],colors[2],changed,tone[0],tone[1],tone[2],s.calls,s.max_tick,s.max_queue);
    g_assert_cmpuint(m->frames,==,COUNT);
    g_assert_cmpuint(m->samples,==,144000);
    g_assert_cmpuint(s.out.played_samples,==,144000);
    g_assert_true(tone[0]>1000 && tone[1]<100 && tone[2]>1000);
    for (int i=0;i<3;i++) g_assert_cmpuint(colors[i],>=,36);
    g_assert_cmpuint(changed,>=,110);
    lilt_replay_free(s.p);
}

static void seek(Session *s,const Pattern *f,gint64 us,guint c,gboolean delayed) {
    guint generation=s->out.generation;
    guint64 before=s->out.played_samples;
    gint64 start_us=g_get_monotonic_time();
    g_assert_true(lilt_replay_seek(s->p,us,NULL));
    gboolean withheld=delayed;
    do {
        tick(s);
        if (withheld && s->out.seeking && s->out.need_video) {
            feed(s,f,2);
            withheld=FALSE;
        }
        if (!s->out.seeking) break;
        g_assert_cmpint(g_get_monotonic_time()-start_us,<,5000000);
        g_usleep(1800);
    } while (TRUE);
    g_assert_false(withheld);
    const LiltPresentation *m=&s->out.media;
    g_print("seek %.2fs in %.3fms: at %"G_GINT64_FORMAT" us, frame %u sample %u\n",
            us/1e6,(g_get_monotonic_time()-start_us)/1000.0,m->position_us,m->frames,m->samples);
    g_assert_cmpuint(s->out.generation,==,generation+1);
    g_assert_cmpuint(s->out.played_samples,==,before);
    g_assert_cmpuint(m->peak,==,0);
    g_assert_cmpint(m->position_us,==,us);
    g_assert_cmpuint(m->samples,==,us*24000/1000000);
    g_assert_cmpuint(marker(m),==,c);
}
static void seeking(const Pattern *f) {
    Session s=start();
    feed(&s,f,1);
    lilt_replay_pause(s.p,TRUE);
    seek(&s,f,2750000,1,FALSE);
    seek(&s,f,500000,0,FALSE);
    for (int i=0;i<5;i++) {
        g_usleep(16000);
        tick(&s);
        g_assert_cmpint(s.state,==,LILT_PRESENTATION_PAUSED);
        g_assert_cmpint(s.out.media.position_us,==,500000);
        g_assert_cmpuint(s.out.media.samples,==,12000);
    }
    seek(&s,f,5500000,2,TRUE);
    lilt_replay_pause(s.p,FALSE);
    guint tail=0;
    for (int i=0;i<180 && s.state!=LILT_PRESENTATION_ENDED;i++) {
        g_usleep(16000);
        tick(&s);
        tail=MAX(tail,s.out.media.peak);
    }
    g_assert_cmpint(s.state,==,LILT_PRESENTATION_ENDED);
    g_assert_true(tail>1000 && s.out.media.frames==COUNT && s.out.media.samples==144000);
    seek(&s,f,2500000,1,FALSE);
    g_print("seeking: %u ticks max=%"G_GINT64_FORMAT"us, resumed PCM peak=%u\n",
            s.calls,s.max_tick,tail);
    lilt_replay_free(s.p);
}
int main(void) {
    Pattern f=fixture();
    realtime(&f);
    seeking(&f);
    g_print("PASS: real clock and seek\n");
    g_bytes_unref(f.owner);
    return 0;
}
