#include "track_internal.h"
#include "wire.h"
#include "../mse/mse.h"
#include <string.h>

enum { MAX_PICTURES=48, PICTURE_BUDGET=12*1024*1024,
       MAX_AUDIO_RECORDS=160, AUDIO_BUDGET=2*LP_HZ, FEED=16384, POLL_MS=12 };

_Static_assert((int)LP_FRAME_BYTES<=(int)PICTURE_BUDGET,"frame must fit the presenter budget");
typedef struct {
    gint64 pts;
    guint width,height,size,samples,played;
    guint8 data[];
} Item;

struct LiltPresenter {
    GMutex lock;
    GCond wake;
    GThread *poller;
    char *mime,*error;
    gboolean pcm,single_track,paused,closing,finish_requested,waiting,done;
    guint head,pending,accepted;
    guint8 input[LP_QUEUE];
    GQueue frames,audio;
    guint frame_bytes,queued_samples;
    gint64 last_video,end_us;
    /* Only the owner replaces front or advances the presentation clock. */
    Item *front;
    Item *blocked; /* borrowed only while the producer waits under lock */
    gint64 at_us,last_tick;
    guint displayed,consumed;
};

static gint64 sample_at(gint64 pts) {
    return (pts*LP_HZ+G_USEC_PER_SEC/2)/G_USEC_PER_SEC;
}
static gboolean full(const LiltPresenter *p,const Item *item) {
    return item->samples ?
        p->audio.length>=MAX_AUDIO_RECORDS || p->queued_samples>AUDIO_BUDGET-item->samples :
        p->frames.length>=MAX_PICTURES || p->frame_bytes>PICTURE_BUDGET-item->size;
}

/* The decoder owns the borrowed event. Copy only once into the queue and
 * transfer video ownership to the UI when it reaches its presentation time. */
static gboolean deliver(LiltPresenter *p,const LiltProgressEvent *e,GError **err) {
    Item *item=g_try_malloc(sizeof *item+e->size);
    if (!item) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Cannot retain a media event.");
        return FALSE;
    }
    *item=(Item){.pts=e->pts_us,.width=e->width,.height=e->height,
                 .size=(guint)e->size,.samples=e->samples};
    memcpy(item->data,e->data,e->size);
    g_mutex_lock(&p->lock);
    while (!p->closing && (p->paused || full(p,item))) {
        p->blocked=item;
        g_cond_wait(&p->wake,&p->lock);
        p->blocked=NULL;
    }
    if (p->closing) {
        g_mutex_unlock(&p->lock);
        g_free(item);
        return FALSE;
    }
    gint64 end;
    if (item->samples) {
        g_queue_push_tail(&p->audio,item);
        p->queued_samples+=item->samples;
        end=((sample_at(item->pts)+item->samples)*G_USEC_PER_SEC+LP_HZ-1)/LP_HZ;
    } else {
        g_queue_push_tail(&p->frames,item);
        p->frame_bytes+=item->size;
        /* A decoded frame has no duration field. Estimate its hold from
         * adjacent PTS values. Do not extrapolate a long discontinuity. */
        gint64 step=p->last_video<0 ? G_USEC_PER_SEC/24 :
                    CLAMP(item->pts-p->last_video,1000,100000);
        p->last_video=item->pts;
        end=item->pts+step;
    }
    p->end_us=MAX(p->end_us,end);
    g_mutex_unlock(&p->lock);
    return TRUE;
}

/* Never hold the state mutex across a process operation, parser call or poll.
 * The only waits while locked release the mutex until a command or tick. */
static gpointer run(gpointer data) {
    LiltPresenter *p=data;
    GError *err=NULL;
    LiltProgress *stream=lilt_progress_open_role(p->mime,p->pcm,p->single_track,&err);
    gboolean sealed=FALSE,ended=FALSE;
    guint8 batch[FEED];
    while (stream) {
        guint capacity=(guint)lilt_progress_capacity(stream);
        g_mutex_lock(&p->lock);
        while (!p->closing && (p->paused ||
               (p->waiting && !p->pending && !p->finish_requested)))
            g_cond_wait(&p->wake,&p->lock);
        if (p->closing) { g_mutex_unlock(&p->lock); break; }
        guint n=MIN(MIN(capacity,p->pending),FEED);
        if (n) {
            guint first=MIN(n,LP_QUEUE-p->head);
            memcpy(batch,p->input+p->head,first);
            if (n>first) memcpy(batch+first,p->input,n-first);
            p->head=(p->head+n)%LP_QUEUE;
            p->pending-=n;
        }
        gboolean finish=p->finish_requested && !p->pending && !sealed;
        p->waiting=FALSE;
        g_mutex_unlock(&p->lock);

        if (n && !lilt_progress_append(stream,batch,n,&err)) break;
        if (finish) {
            if (!lilt_progress_finish(stream,&err)) break;
            sealed=TRUE;
        }
        LiltProgressEvent e;
        LiltProgressStatus status=lilt_progress_next(stream,&e,POLL_MS,&err);
        if (status==LILT_PROGRESS_ERROR) break;
        if (status==LILT_PROGRESS_END) { ended=TRUE; break; }
        if (status==LILT_PROGRESS_FRAME || status==LILT_PROGRESS_PCM) {
            if (!deliver(p,&e,&err)) break;
        } else if (status==LILT_PROGRESS_NEED_BYTES) {
            if (sealed) {
                g_set_error_literal(&err,G_IO_ERROR,G_IO_ERROR_PARTIAL_INPUT,
                                    "Decoder requested data past the sealed input.");
                break;
            }
            g_mutex_lock(&p->lock);
            p->waiting=TRUE;
            g_mutex_unlock(&p->lock);
        }
    }
    lilt_progress_free(stream);
    g_mutex_lock(&p->lock);
    p->waiting=FALSE;
    p->done=ended;
    if (!p->closing && !ended)
        p->error=g_strdup(err?err->message:"Incremental media stopped.");
    g_mutex_unlock(&p->lock);
    g_clear_error(&err);
    return NULL;
}

LiltPresenter *lilt_presenter_new(const char *mime,gboolean dummy_pcm,GError **err) {
    return lilt_presenter_open_role(mime,dummy_pcm,FALSE,err);
}
LiltPresenter *lilt_presenter_open_role(const char *mime,gboolean dummy_pcm,
                                        gboolean single_track,GError **err) {
    if (!lilt_mse_supported(mime)) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Unsupported media type.");
        return NULL;
    }
    LiltPresenter *p=g_try_new0(LiltPresenter,1);
    if (!p) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Cannot allocate a presenter.");
        return NULL;
    }
    g_mutex_init(&p->lock);
    g_cond_init(&p->wake);
    g_queue_init(&p->frames);
    g_queue_init(&p->audio);
    p->mime=g_strdup(mime);
    p->pcm=dummy_pcm;
    p->single_track=single_track;
    p->last_video=-1;
    p->poller=g_thread_try_new("lilt-present",run,p,err);
    if (!p->poller) { lilt_presenter_free(p); return NULL; }
    return p;
}

static gboolean closed(const LiltPresenter *p) {
    return p->finish_requested || p->closing || p->error || p->done;
}
gsize lilt_presenter_capacity(LiltPresenter *p) {
    if (!p) return 0;
    g_mutex_lock(&p->lock);
    gsize n=closed(p)?0:MIN(LP_QUEUE-p->pending,LP_INPUT-p->accepted);
    g_mutex_unlock(&p->lock);
    return n;
}
static gboolean reject(GError **err,GIOErrorEnum code,const char *text) {
    g_set_error_literal(err,G_IO_ERROR,code,text);
    return FALSE;
}

gboolean lilt_presenter_append(LiltPresenter *p,const guint8 *data,gsize n,GError **err) {
    if (!p || (n && !data)) return reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Missing media input.");
    g_mutex_lock(&p->lock);
    if (closed(p)) {
        g_mutex_unlock(&p->lock);
        return reject(err,G_IO_ERROR_CLOSED,"Presenter input is closed.");
    }
    if (n>LP_INPUT-p->accepted) {
        g_mutex_unlock(&p->lock);
        return reject(err,G_IO_ERROR_NO_SPACE,"Media exceeds 4 MiB.");
    }
    if (n>LP_QUEUE-p->pending) {
        g_mutex_unlock(&p->lock);
        return reject(err,G_IO_ERROR_WOULD_BLOCK,"Split this append or retry after a tick.");
    }
    if (n) {
        guint tail=(p->head+p->pending)%LP_QUEUE;
        gsize first=MIN(n,LP_QUEUE-tail);
        memcpy(p->input+tail,data,first);
        if (n>first) memcpy(p->input,data+first,n-first);
        p->pending+=(guint)n;
        p->accepted+=(guint)n;
        g_cond_signal(&p->wake);
    }
    g_mutex_unlock(&p->lock);
    return TRUE;
}

gboolean lilt_presenter_finish(LiltPresenter *p,GError **err) {
    if (!p) return reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Missing presenter.");
    g_mutex_lock(&p->lock);
    if (closed(p)) {
        g_mutex_unlock(&p->lock);
        return reject(err,G_IO_ERROR_CLOSED,"Presenter input is closed.");
    }
    p->finish_requested=TRUE;
    g_cond_signal(&p->wake);
    g_mutex_unlock(&p->lock);
    return TRUE;
}
void lilt_presenter_pause(LiltPresenter *p,gboolean paused) {
    if (!p) return;
    g_mutex_lock(&p->lock);
    if (p->paused!=!!paused) {
        p->paused=!!paused;
        p->last_tick=0; /* exclude the entire paused interval */
        g_cond_signal(&p->wake);
    }
    g_mutex_unlock(&p->lock);
}

static guint advance(LiltPresenter *p,gint64 now) {
    if (p->last_tick && now>p->last_tick) {
        gint64 delta=MIN(now-p->last_tick,250000);
        p->at_us=MIN(p->at_us+delta,p->end_us);
    }
    p->last_tick=p->at_us<p->end_us ? MAX(p->last_tick,now) : 0;
    Item *item;
    while ((item=g_queue_peek_head(&p->frames)) && item->pts<=p->at_us) {
        g_free(p->front);
        p->front=g_queue_pop_head(&p->frames);
        p->frame_bytes-=item->size;
        ++p->displayed;
    }
    guint peak=0;
    gint64 tick=p->at_us*LP_HZ/G_USEC_PER_SEC;
    while ((item=g_queue_peek_head(&p->audio))) {
        gint64 limit=tick-sample_at(item->pts);
        if (limit<=item->played) break;
        guint end=(guint)MIN(limit,item->samples);
        for (guint i=item->played;i<end;i++) {
            int s=(gint16)(item->data[2*i]|(item->data[2*i+1]<<8));
            peak=MAX(peak,(guint)ABS(s));
        }
        p->consumed+=end-item->played;
        p->queued_samples-=end-item->played;
        item->played=end;
        if (end<item->samples) break;
        g_free(g_queue_pop_head(&p->audio));
    }
    g_cond_signal(&p->wake);
    return peak;
}
LiltPresentationState lilt_presenter_tick(LiltPresenter *p,gint64 now,LiltPresentation *out) {
    return lilt_presenter_sample(p,now,out,NULL);
}
LiltPresentationState lilt_presenter_sample(LiltPresenter *p,gint64 now,
                                             LiltPresentation *out,gboolean *quiet) {
    if (quiet) *quiet=FALSE;
    if (!p || !out) {
        if (out) *out=(LiltPresentation){.frame_us=-1,.error="Missing presenter."};
        return LILT_PRESENTATION_FAILED;
    }
    if (now<=0) now=g_get_monotonic_time();
    g_mutex_lock(&p->lock);
    gboolean demand=p->waiting && !p->pending && !p->finish_requested;
    guint peak=0;
    if (!p->error && !p->paused) peak=advance(p,now);
    /* A replay seek must not confuse the first decoded track reaching
     * the target with all interleaved packets being ready at that time. */
    if (quiet) *quiet=p->done || demand || (p->blocked && full(p,p->blocked));
    LiltPresentationState state=
        p->error ? LILT_PRESENTATION_FAILED :
        p->done && p->at_us>=p->end_us && !p->frames.length && !p->audio.length ?
            LILT_PRESENTATION_ENDED :
        p->paused ? LILT_PRESENTATION_PAUSED :
        p->at_us<p->end_us ? LILT_PRESENTATION_PLAYING :
        demand ? LILT_PRESENTATION_STARVED : LILT_PRESENTATION_READY;
    *out=(LiltPresentation){
        .position_us=p->at_us,.frame_us=-1,.buffered_until_us=p->end_us,
        .frames=p->displayed,.samples=p->consumed,.peak=peak,
        .queued_frames=p->frames.length,.queued_samples=p->queued_samples,
        .need_bytes=demand,.error=p->error
    };
    if (p->front) {
        out->pixels=p->front->data;
        out->frame_us=p->front->pts;
        out->width=p->front->width;
        out->height=p->front->height;
        out->stride=p->front->width*LP_BPP;
    }
    g_mutex_unlock(&p->lock);
    return state;
}

void lilt_presenter_free(LiltPresenter *p) {
    if (!p) return;
    g_mutex_lock(&p->lock);
    p->closing=TRUE;
    g_cond_signal(&p->wake);
    g_mutex_unlock(&p->lock);
    if (p->poller) g_thread_join(p->poller);
    g_queue_clear_full(&p->frames,g_free);
    g_queue_clear_full(&p->audio,g_free);
    g_free(p->front);
    g_free(p->mime);
    g_free(p->error);
    g_cond_clear(&p->wake);
    g_mutex_clear(&p->lock);
    g_free(p);
}
