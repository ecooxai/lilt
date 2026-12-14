#include "timeline.h"
#include "../mse/mse.h"
#include <stdio.h>
#include <string.h>

/* Expectations are for the local FFmpeg 4.4 fixtures, not byte offsets.
 * In particular the muxed MP4 video starts with 775, not 512, clock ticks.
 * WebM Opus ends with DiscardPadding, not a full 20 ms packet. */
typedef struct {
    const char *file;
    guint kind, segments;
    gint64 first_video, video[5], audio[5];
} Fixture;
static const Fixture cases[]={
    {"segments.mp4",3,4,0,{521403,1021403,1521403,2021403},{533333,1024000,1536000,2021333}},
    {"segments.webm",3,5,7000,{506667,1006667,1506667,2006667,2006667},
                              {474500,974500,1474500,1974500,2001000}},
    {"video.mp4",1,4,0,{500000,1000000,1500000,2000000},{0}},
    {"video.webm",1,4,0,{541667,1083667,1624667,1999667},{0}},
    {"audio.mp4",2,4,0,{0},{512000,1024000,1536000,2021333}},
    {"audio.webm",2,5,0,{0},{474500,974500,1474500,1974500,2001000}}
};
static void one(const LiltRanges *r,gint64 start,gint64 end) {
    g_assert_cmpuint(r->count,==,end?1:0);
    if (end) {
        g_assert_cmpint(r->ranges[0].start_us,==,start);
        g_assert_cmpint(r->ranges[0].end_us,==,end);
    }
}
static void compare(const Fixture *f,const LiltTimeline *t,guint units) {
    if (!units) {
        g_assert_false(t->video.count || t->audio.count || t->buffered.count);
        return;
    }
    g_assert_cmpuint(t->tracks,==,f->kind);
    g_assert_cmpuint(units,<=,f->segments);
    gint64 v=f->video[units-1], a=f->audio[units-1];
    one(&t->video,f->first_video,v);
    one(&t->audio,0,a);
    one(&t->buffered,f->first_video,v&&a?MIN(v,a):MAX(v,a));
}
/* Compare packet counts and first/last PTS against a separate demuxer.
 * FFprobe reports WebM in 1 ms units and rounds Opus delay to 7 ms;
 * durations in the timing parser use the exact TrackEntry values. */
static void reference(const Fixture *f,gboolean audio,const LiltRanges *r) {
    gchar *path=g_strdup_printf("%s.%c.pts",f->file,audio?'a':'v');
    FILE *fp=fopen(path,"r");
    g_assert_nonnull(fp);
    g_free(path);
    char line[200];
    gint64 first=0,last=0;
    guint count=0;
    while (fgets(line,sizeof line,fp)) {
        if (!g_str_has_prefix(line,"pts=")) continue;
        last=g_ascii_strtoll(line+4,NULL,10);
        if (!count++) first=last;
    }
    fclose(fp);
    gboolean mp4=g_str_has_suffix(f->file,"mp4");
    g_assert_cmpuint(count,==,audio?(mp4?95:101):48);
    if (!audio && mp4) {
        g_assert_cmpint(first,==,0);
        one(r,0,((last+512)*1000000+6144)/12288);
    } else if (mp4) {
        g_assert_cmpint(first,==,0);
        one(r,0,((last+768)*1000000+24000)/48000);
    } else if (!audio) {
        one(r,first*1000,last*1000+41667);
    } else {
        g_assert_cmpint(first,==,-7);
        one(r,0,last*1000+500+20000-13500);
    }
}
static void verify(gconstpointer user) {
    const Fixture *f=user;
    gchar *raw=NULL;
    gsize n;
    g_assert_true(g_file_get_contents(f->file,&raw,&n,NULL));
    const guint8 *bytes=(const guint8 *)raw;
    LiltMse *m=lilt_mse_new(g_str_has_suffix(f->file,"mp4")?"video/mp4":"video/webm",NULL);
    g_assert_nonnull(m);
    LiltTimeline t;
    guint chunks=0, prior=0;
    for (gsize pos=0;pos<n;) {
        gsize length=MIN((gsize)17,n-pos);
        g_assert_true(lilt_mse_append(m,bytes+pos,length,NULL));
        pos+=length;
        gsize avail;
        const guint8 *p=lilt_mse_prefix(m,&avail);
        g_assert_cmpuint(avail,==,pos);
        g_assert_true(lilt_timeline_scan(p,avail,&t));
        guint units=lilt_mse_segments(m);
        compare(f,&t,units);
        if (!prior && units) g_assert_cmpuint(pos,<,n);
        prior=units;
        ++chunks;
    }
    g_assert_cmpuint(prior,==,f->segments);
    GBytes *sealed=lilt_mse_end(m,NULL);
    g_assert_nonnull(sealed);
    g_assert_true(lilt_timeline_scan(g_bytes_get_data(sealed,NULL),g_bytes_get_size(sealed),&t));
    compare(f,&t,f->segments);
    if (f->kind&1) reference(f,FALSE,&t.video);
    if (f->kind&2) reference(f,TRUE,&t.audio);
    g_test_message("%s: %u prefix checks, %u segment(s), final [%"G_GINT64_FORMAT",%"G_GINT64_FORMAT") us",
                   f->file,chunks,prior,t.buffered.ranges[0].start_us,t.buffered.ranges[0].end_us);
    g_bytes_unref(sealed);
    lilt_mse_reset(m);
    gsize avail;
    const guint8 *empty=lilt_mse_prefix(m,&avail);
    g_assert_true(lilt_timeline_scan(empty,avail,&t));
    compare(f,&t,0);
    g_assert_cmpuint(t.tracks,==,0);
    g_assert_true(lilt_mse_append(m,bytes,n,NULL));
    const guint8 *again=lilt_mse_prefix(m,&avail);
    g_assert_true(lilt_timeline_scan(again,avail,&t));
    compare(f,&t,f->segments);
    lilt_mse_free(m);
    g_free(raw);
}

static LiltRanges track(const char *name) {
    gchar *raw;
    gsize n;
    LiltTimeline t;
    g_assert_true(g_file_get_contents(name,&raw,&n,NULL));
    g_assert_true(lilt_timeline_scan((const guint8 *)raw,n,&t));
    g_free(raw);
    return t.buffered;
}
static void paired(void) {
    for (guint i=0;i<2;i++) {
        LiltRanges v=track(cases[2+i].file), a=track(cases[4+i].file), both;
        gint64 end=i?1999667:2000000;
        g_assert_true(lilt_ranges_intersect(&v,&a,&both));
        one(&both,0,end);
        g_assert_true(lilt_ranges_window(&a,250000,0,G_MAXINT64,&a));
        g_assert_true(lilt_ranges_intersect(&v,&a,&both));
        one(&both,250000,end);
        g_assert_true(lilt_ranges_window(&both,-300000,10000,1000000,&both));
        one(&both,10000,1000000);
        g_assert_true(lilt_ranges_window(&a,0,0,250000,&a));
        g_assert_true(lilt_ranges_intersect(&v,&a,&both));
        one(&both,0,0);
    }
}
static void gaps(void) {
    /* Drop a real, independently decodable half-second fragment. No edits
     * to timestamps, media contents or existing fixtures. */
    gchar *raw;
    gsize n;
    g_assert_true(g_file_get_contents("video.mp4",&raw,&n,NULL));
    const guint8 *p=(const guint8 *)raw;
    guint fragments=0;
    LiltMse *m=lilt_mse_new("video/mp4",NULL);
    for (gsize i=0;i<n;) {
        g_assert_cmpuint(n-i,>=,8);
        guint32 size;
        memcpy(&size,p+i,4);
        size=GUINT32_FROM_BE(size);
        g_assert_cmpuint(size,>=,8);
        g_assert_cmpuint(size,<=,n-i);
        if (!memcmp(p+i+4,"moof",4)) ++fragments;
        if (fragments!=2 && memcmp(p+i+4,"mfra",4))
            g_assert_true(lilt_mse_append(m,p+i,size,NULL));
        i+=size;
    }
    g_assert_cmpuint(lilt_mse_segments(m),==,3);
    gsize avail;
    const guint8 *bytes=lilt_mse_prefix(m,&avail);
    LiltTimeline t;
    g_assert_true(lilt_timeline_scan(bytes,avail,&t));
    g_assert_cmpuint(t.video.count,==,2);
    LiltRanges a=track("audio.mp4");
    g_assert_true(lilt_ranges_window(&a,125000,0,1500000,&a));
    g_assert_true(lilt_ranges_intersect(&a,&t.buffered,&a));
    g_assert_cmpuint(a.count,==,2);
    g_assert_cmpint(a.ranges[0].start_us,==,125000);
    g_assert_cmpint(a.ranges[0].end_us,==,500000);
    g_assert_cmpint(a.ranges[1].start_us,==,1000000);
    g_assert_cmpint(a.ranges[1].end_us,==,1500000);
    lilt_mse_free(m);
    g_free(raw);
}
static void bounds(void) {
    LiltTimeline t;
    guint8 *b=g_malloc0(LILT_TIMELINE_MAX_BYTES+1);
    g_assert_false(lilt_timeline_scan(b,LILT_TIMELINE_MAX_BYTES+1,&t));
    g_assert_cmpuint(t.buffered.count,==,0);
    g_free(b);
    LiltRanges a={0}, b2={0}, target;
    for (guint i=0;i<LILT_TIMELINE_MAX_RANGES;i++) {
        a.ranges[a.count++]=(LiltTimeRange){i*10,i*10+9};
        b2.ranges[b2.count++]=(LiltTimeRange){i*10+4,i*10+13};
    }
    g_assert_false(lilt_ranges_intersect(&a,&b2,&target));
    g_assert_cmpuint(target.count,==,0);
    g_assert_false(lilt_ranges_window(&a,G_MAXINT64,0,G_MAXINT64,&target));
    g_assert_cmpuint(target.count,==,0);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    for (guint i=0;i<G_N_ELEMENTS(cases);i++) {
        gchar *name=g_strconcat("/timeline/",cases[i].file,NULL);
        g_test_add_data_func(name,&cases[i],verify);
        g_free(name);
    }
    g_test_add_func("/timeline/paired",paired);
    g_test_add_func("/timeline/gaps",gaps);
    g_test_add_func("/timeline/bounds",bounds);
    return g_test_run();
}
