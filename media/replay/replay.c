#define _POSIX_C_SOURCE 200809L
#include "replay.h"
#include "../splitprogress/split.h"
#include "../incremental/wire.h"
#include "../incremental/track_internal.h"
#include <string.h>

enum { MAX_SPANS=4096, FEED_SLICES=32, SEEK_STEPS=4, STEP_US=250000 };
typedef struct { GBytes *owner; guint offset,n; } Span;
typedef struct {
    GArray *spans;
    guint index,skip;
    gboolean sealed,sent_end;
} Track;
typedef struct { LiltPresenter *mux; LiltSplit *split; } Engine;
typedef struct { Engine old; gint done; } Retirement;
struct LiltReplay {
    char *video,*audio,*error;
    gint64 offset;
    gboolean pcm,paused,seeking,force_rewind,mux_quiet;
    GHashTable *owners;
    guint accepted,retained,count,generation;
    Track tracks[2];
    Engine active;
    Retirement retired;
    GThread *joiner;
    gint64 clock,last,target,cursor,horizon,video_end,audio_end;
    guint64 played;
    LiltPresentation front;
    GBytes *hold;
};

static gboolean reject(GError **err,GIOErrorEnum code,const char *text) {
    g_set_error_literal(err,G_IO_ERROR,code,text);
    return FALSE;
}

static void close_engine(Engine *e) {
    lilt_presenter_free(e->mux);
    lilt_split_free(e->split);
    *e=(Engine){0};
}
static gboolean open_engine(LiltReplay *p,GError **err) {
    for (int i=0;i<2;i++) {
        p->tracks[i].index=p->tracks[i].skip=0;
        p->tracks[i].sent_end=FALSE;
    }
    p->cursor=p->last=0;
    p->clock=1; /* zero would select real time in the underlying API */
    if (p->audio) {
        p->active.split=lilt_split_new(p->video,p->audio,p->offset,err);
        return p->active.split!=NULL;
    }
    p->active.mux=lilt_presenter_new(p->video,p->pcm,err);
    return p->active.mux!=NULL;
}

static LiltReplay *create(const char *video,const char *audio,gint64 offset,
                          gboolean pcm,GError **err) {
    if (!video || strnlen(video,256)>=256 || (audio && strnlen(audio,256)>=256)) {
        reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Invalid replay media type.");
        return NULL;
    }
    LiltReplay *p=g_new0(LiltReplay,1);
    p->video=g_strdup(video);
    p->audio=g_strdup(audio);
    p->pcm=pcm;
    p->offset=offset;
    p->front.frame_us=p->target=-1;
    p->owners=g_hash_table_new_full(g_direct_hash,g_direct_equal,
                                     (GDestroyNotify)g_bytes_unref,NULL);
    for (int i=0;i<2;i++) p->tracks[i].spans=g_array_new(FALSE,FALSE,sizeof(Span));
    if (!open_engine(p,err)) { lilt_replay_free(p); return NULL; }
    return p;
}
LiltReplay *lilt_replay_new(const char *mime,gboolean dummy_pcm,GError **err) {
    return create(mime,NULL,0,dummy_pcm,err);
}
LiltReplay *lilt_replay_new_split(const char *video,const char *audio,
                                  gint64 offset,GError **err) {
    if (!audio) {
        reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Missing audio type.");
        return NULL;
    }
    return create(video,audio,offset,TRUE,err);
}

static gboolean writable(LiltReplay *p,gboolean audio) {
    return p && !p->error && (!audio || p->audio) && !p->tracks[!!audio].sealed;
}

gsize lilt_replay_capacity(LiltReplay *p,gboolean audio) {
    if (!writable(p,audio) || p->count>=MAX_SPANS) return 0;
    return LP_INPUT-p->accepted;
}

gboolean lilt_replay_append_bytes(LiltReplay *p,gboolean audio,GBytes *owner,
                                   gsize offset,gsize n,GError **err) {
    if (!writable(p,audio))
        return reject(err,G_IO_ERROR_CLOSED,"Track is absent or closed.");
    gsize size=owner ? g_bytes_get_size(owner) : 0;
    if (!owner || offset>size || n>size-offset)
        return reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Invalid media slice.");
    if (!n) return TRUE;
    gboolean known=g_hash_table_contains(p->owners,owner);
    if (n>LP_INPUT-p->accepted || (!known && size>LP_INPUT-p->retained))
        return reject(err,G_IO_ERROR_NO_SPACE,"Replay bytes exceed 4 MiB.");
    GArray *list=p->tracks[!!audio].spans;
    Span *last=list->len?&g_array_index(list,Span,list->len-1):NULL;
    if (last && last->owner==owner && last->offset+last->n==offset) {
        Track *t=&p->tracks[!!audio];
        /* If the previous span was already fully submitted, only its new
         * suffix must enter the current decoder; rewinds see the whole span. */
        if (t->index==list->len) { --t->index; t->skip=last->n; }
        last->n+=(guint)n;
    } else {
        if (p->count>=MAX_SPANS)
            return reject(err,G_IO_ERROR_NO_SPACE,"Too many separate replay slices.");
        if (!known) {
            g_hash_table_add(p->owners,g_bytes_ref(owner));
            p->retained+=(guint)size;
        }
        Span span={owner,(guint)offset,(guint)n};
        g_array_append_val(list,span);
        ++p->count;
    }
    p->accepted+=(guint)n;
    return TRUE;
}

gboolean lilt_replay_append(LiltReplay *p,gboolean audio,const guint8 *data,gsize n,
                             GError **err) {
    if (!writable(p,audio)) return reject(err,G_IO_ERROR_CLOSED,"Track is absent or closed.");
    if (!n) return TRUE;
    if (!data) return reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Missing replay data.");
    if (n>lilt_replay_capacity(p,audio) || n>LP_INPUT-p->retained)
        return reject(err,G_IO_ERROR_NO_SPACE,"No remaining replay capacity.");
    g_autoptr(GBytes) copy=g_bytes_new(data,n);
    return lilt_replay_append_bytes(p,audio,copy,0,n,err);
}

gboolean lilt_replay_finish(LiltReplay *p,gboolean audio,GError **err) {
    if (!writable(p,audio)) return reject(err,G_IO_ERROR_CLOSED,"Track is absent or closed.");
    p->tracks[!!audio].sealed=TRUE;
    return TRUE;
}

/* At most 32 source slices and 128 KiB per track per UI tick. The cache
 * belongs to this owner; the asynchronous decoder copies to its own ring. */
static gboolean pump(LiltReplay *p,int audio,GError **err) {
    Track *t=&p->tracks[audio];
    Engine *e=&p->active;
    guint budget=LP_QUEUE;
    for (guint i=0;i<FEED_SLICES && budget && t->index<t->spans->len;i++) {
        Span *s=&g_array_index(t->spans,Span,t->index);
        gsize cap=e->split?lilt_split_capacity(e->split,audio):lilt_presenter_capacity(e->mux);
        guint n=MIN(MIN((guint)cap,budget),s->n-t->skip);
        if (!n) break;
        const guint8 *data=g_bytes_get_data(s->owner,NULL);
        data+=s->offset+t->skip;
        if (e->split ? !lilt_split_append(e->split,audio,data,n,err) :
                        !lilt_presenter_append(e->mux,data,n,err)) return FALSE;
        budget-=n;
        t->skip+=n;
        if (t->skip==s->n) { ++t->index; t->skip=0; }
    }
    if (t->sealed && t->index==t->spans->len && !t->sent_end) {
        if (e->split ? !lilt_split_finish(e->split,audio,err) :
                        !lilt_presenter_finish(e->mux,err)) return FALSE;
        t->sent_end=TRUE;
    }
    return TRUE;
}

static gpointer retire(gpointer data) {
    Retirement *r=data;
    close_engine(&r->old);
    g_atomic_int_set(&r->done,1);
    return NULL;
}

/* Close on a private thread before replacement, so cancellation of a
 * decoder waiting on its first bytes does not block the UI clock. */
static gboolean begin_rewind(LiltReplay *p,GError **err) {
    p->retired.old=p->active;
    p->active=(Engine){0};
    g_atomic_int_set(&p->retired.done,0);
    p->joiner=g_thread_try_new("lilt-rewind",retire,&p->retired,err);
    return p->joiner!=NULL;
}

void lilt_replay_pause(LiltReplay *p,gboolean paused) {
    if (!p || p->paused==!!paused) return;
    p->paused=!!paused;
    p->last=0;
}

gboolean lilt_replay_seek(LiltReplay *p,gint64 target,GError **err) {
    if (!p || p->error) return reject(err,G_IO_ERROR_CLOSED,"Replay is closed.");
    if (target<0 || target>LP_SECONDS*G_USEC_PER_SEC+ABS(p->offset))
        return reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Seek outside the session time limit.");
    if (!p->seeking && p->front.pixels) {
        p->hold=g_bytes_new(p->front.pixels,(gsize)p->front.stride*p->front.height);
        p->front.pixels=g_bytes_get_data(p->hold,NULL);
    }
    p->seeking=TRUE;
    p->target=target;
    p->last=0;
    return TRUE;
}
gboolean lilt_replay_restart(LiltReplay *p,GError **err) {
    if (!lilt_replay_seek(p,0,err)) return FALSE;
    p->paused=FALSE;
    p->force_rewind=TRUE;
    return TRUE;
}

static LiltPresentationState sample(LiltReplay *p,LiltPresentation *view,LiltReplayView *out) {
    LiltPresentationState state;
    if (p->active.split) {
        LiltSplitPresentation v;
        state=lilt_split_tick(p->active.split,p->clock,&v);
        *view=v.media;
        out->need_video=v.need_video;
        out->need_audio=v.need_audio;
        p->video_end=MAX(p->video_end,v.video_until_us);
        p->audio_end=MAX(p->audio_end,v.audio_until_us);
    } else {
        state=lilt_presenter_sample(p->active.mux,p->clock,view,&p->mux_quiet);
        out->need_video=view->need_bytes;
    }
    if (state==LILT_PRESENTATION_FAILED)
        p->error=g_strdup(view->error?view->error:"Media presentation failed.");
    p->cursor=view->position_us;
    p->horizon=MAX(p->horizon,view->buffered_until_us);
    return state;
}

static gboolean needs(const Track *t) {
    return !t->sealed && t->index==t->spans->len;
}
static LiltPresentationState publish(LiltReplay *p,LiltReplayView *out,
                                     LiltPresentationState state) {
    out->seeking=p->seeking;
    out->paused=p->paused;
    out->target_us=p->target;
    out->generation=p->generation;
    out->played_samples=p->played;
    out->video_until_us=p->video_end;
    out->audio_until_us=p->audio_end;
    out->need_video=out->need_video && needs(&p->tracks[0]);
    out->need_audio=out->need_audio && needs(&p->tracks[1]);
    out->media=p->front;
    out->media.buffered_until_us=p->horizon;
    out->media.need_bytes=out->need_video || out->need_audio;
    if (p->error) {
        out->media=(LiltPresentation){.frame_us=-1,.error=p->error};
        return LILT_PRESENTATION_FAILED;
    }
    if (p->seeking) {
        out->media.peak=0;
        return state==LILT_PRESENTATION_STARVED && out->media.need_bytes ?
            LILT_PRESENTATION_STARVED:LILT_PRESENTATION_READY;
    }
    if (state==LILT_PRESENTATION_ENDED) return state;
    if (p->paused) return LILT_PRESENTATION_PAUSED;
    if (state==LILT_PRESENTATION_STARVED && !out->media.need_bytes)
        return LILT_PRESENTATION_READY;
    return state;
}

LiltPresentationState lilt_replay_tick(LiltReplay *p,gint64 now,LiltReplayView *out) {
    if (out) *out=(LiltReplayView){.media.frame_us=-1,.target_us=-1};
    if (!p || !out) {
        if (out) out->media.error="Missing replay session.";
        return LILT_PRESENTATION_FAILED;
    }
    if (p->error) return publish(p,out,LILT_PRESENTATION_FAILED);
    if (now<=0) now=g_get_monotonic_time();
    GError *err=NULL;
    if (p->joiner) {
        if (!g_atomic_int_get(&p->retired.done))
            return publish(p,out,LILT_PRESENTATION_READY);
        g_thread_join(p->joiner);
        p->joiner=NULL;
        if (!open_engine(p,&err)) goto bad;
        p->force_rewind=FALSE;
    }
    if (p->seeking && (p->force_rewind || p->target<p->cursor)) {
        if (!begin_rewind(p,&err)) goto bad;
        return publish(p,out,LILT_PRESENTATION_READY);
    }
    if (!pump(p,0,&err) || (p->audio && !pump(p,1,&err))) goto bad;
    LiltPresentation view;
    LiltPresentationState state=sample(p,&view,out);
    if (p->error) return publish(p,out,state);
    if (p->seeking) {
        for (int i=0;i<SEEK_STEPS && state==LILT_PRESENTATION_PLAYING &&
             p->cursor<p->target;i++) {
            gint64 delta=MIN(p->target-p->cursor,view.buffered_until_us-p->cursor);
            if (delta<=0) break;
            p->clock+=MIN(delta,STEP_US);
            state=sample(p,&view,out);
            if (p->error) return publish(p,out,state);
        }
        if (state!=LILT_PRESENTATION_ENDED && (p->cursor<p->target ||
            view.buffered_until_us<=p->target)) return publish(p,out,state);
        /* When media packets arrive in track order the video clock can
         * reach a seek target before the accompanying PCM has arrived, or
         * vice versa. Until the producer has drained its current input, wait
         * for a subsequent record from each requested track. */
        if (!p->audio && !p->mux_quiet &&
            (!view.queued_frames || (p->pcm && !view.queued_samples)))
            return publish(p,out,state);
        p->seeking=FALSE;
        p->target=-1;
        p->generation++;
        g_clear_pointer(&p->hold,g_bytes_unref);
        view.peak=0;
    } else {
        guint peak=view.peak;
        if (!p->paused && p->last && now>p->last && state==LILT_PRESENTATION_PLAYING) {
            p->clock+=MIN(now-p->last,STEP_US);
            state=sample(p,&view,out);
            if (p->error) return publish(p,out,state);
            peak=MAX(peak,view.peak);
        }
        view.peak=p->paused ? 0:peak;
        if (!p->paused && view.samples>p->front.samples) p->played+=view.samples-p->front.samples;
    }
    p->front=view;
    p->last=!p->paused && state==LILT_PRESENTATION_PLAYING?MAX(p->last,now):0;
    return publish(p,out,state);
bad:
    p->error=g_strdup(err?err->message:"Replay operation failed.");
    g_clear_error(&err);
    return publish(p,out,LILT_PRESENTATION_FAILED);
}

gboolean lilt_replay_range(const LiltReplay *p,gint64 *start,gint64 *end) {
    gint64 horizon=p && !p->error?p->horizon:0;
    if (start) *start=0;
    if (end) *end=horizon;
    return horizon>0;
}

void lilt_replay_free(LiltReplay *p) {
    if (!p) return;
    if (p->joiner) g_thread_join(p->joiner);
    close_engine(&p->retired.old);
    close_engine(&p->active);
    g_clear_pointer(&p->hold,g_bytes_unref);
    for (int i=0;i<2;i++) g_array_unref(p->tracks[i].spans);
    g_hash_table_unref(p->owners);
    g_free(p->video); g_free(p->audio); g_free(p->error); g_free(p);
}
