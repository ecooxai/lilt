#include "split.h"
#include "../incremental/track_internal.h"
#include "../incremental/wire.h"
#include "../mse/types.h"

struct LiltSplit {
    LiltPresenter *track[2];
    gint64 delay[2],position,last;
    guint accepted;
    gboolean paused,started,ended,failed;
    const char *error;
};
typedef struct {
    LiltPresentation view;
    LiltPresentationState state;
} Track;

static gboolean reject(GError **err,GIOErrorEnum code,const char *reason) {
    g_set_error_literal(err,G_IO_ERROR,code,reason);
    return FALSE;
}

LiltSplit *lilt_split_new(const char *video_type,const char *audio_type,
                          gint64 audio_offset_us,GError **err) {
    int muxed=0;
    int vf=lilt_mse_track_kind(video_type,&muxed);
    int af=lilt_mse_track_kind(audio_type,NULL);
    if (vf<=0 || muxed || af!=-vf) {
        reject(err,G_IO_ERROR_NOT_SUPPORTED,"Expected separate same-family video and audio.");
        return NULL;
    }
    g_autofree char *lower=g_ascii_strdown(audio_type,-1);
    if (strstr(lower,"vorbis")) {
        reject(err,G_IO_ERROR_NOT_SUPPORTED,"The incremental WebM track requires Opus.");
        return NULL;
    }
    if (audio_offset_us< -5*G_USEC_PER_SEC || audio_offset_us>5*G_USEC_PER_SEC) {
        reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Track offset exceeds five seconds.");
        return NULL;
    }
    LiltSplit *p=g_new0(LiltSplit,1);
    p->delay[0]=MAX(-audio_offset_us,0);
    p->delay[1]=MAX(audio_offset_us,0);
    for (int i=0;i<2;i++) {
        p->track[i]=lilt_presenter_open_role(lilt_mse_container(vf),i,TRUE,err);
        if (!p->track[i]) { lilt_split_free(p); return NULL; }
    }
    return p;
}

gsize lilt_split_capacity(LiltSplit *p,gboolean audio) {
    if (!p || p->failed || p->ended) return 0;
    return MIN(lilt_presenter_capacity(p->track[!!audio]),LP_INPUT-p->accepted);
}

gboolean lilt_split_append(LiltSplit *p,gboolean audio,const guint8 *data,gsize n,
                           GError **err) {
    if (!p || p->failed || p->ended)
        return reject(err,G_IO_ERROR_CLOSED,"Split media is closed.");
    if (n>LP_INPUT-p->accepted)
        return reject(err,G_IO_ERROR_NO_SPACE,"Combined input exceeds 4 MiB.");
    if (!lilt_presenter_append(p->track[!!audio],data,n,err)) return FALSE;
    p->accepted+=(guint)n;
    return TRUE;
}

gboolean lilt_split_finish(LiltSplit *p,gboolean audio,GError **err) {
    if (!p || p->failed || p->ended)
        return reject(err,G_IO_ERROR_CLOSED,"Split media is closed.");
    return lilt_presenter_finish(p->track[!!audio],err);
}

void lilt_split_pause(LiltSplit *p,gboolean pause) {
    if (!p || p->failed || p->ended || p->paused==!!pause) return;
    p->paused=!!pause;
    p->last=0;
    for (int i=0;i<2;i++) lilt_presenter_pause(p->track[i],pause);
}

/* Both presenters see only the same logical clock minus their individual
 * delay. Add 1 because 0 selects real time in the underlying public API. */
static gboolean snapshot(LiltSplit *p,Track t[2]) {
    for (int i=0;i<2;i++) {
        gint64 logical=MAX(p->position-p->delay[i],0);
        t[i].state=lilt_presenter_tick(p->track[i],logical+1,&t[i].view);
        if (t[i].state==LILT_PRESENTATION_FAILED) {
            p->failed=TRUE;
            p->error=t[i].view.error;
            return FALSE;
        }
    }
    return TRUE;
}

static gint64 horizon(LiltSplit *p,const Track t[2]) {
    if (!p->started) return 0;
    /* A finished shorter track holds its last picture (or stops adding
     * samples) without cutting off the other track. A merely starved track
     * must instead freeze BOTH tracks at the shorter buffered horizon. */
    gint64 v=t[0].view.buffered_until_us+p->delay[0];
    gint64 a=t[1].view.buffered_until_us+p->delay[1];
    if (t[0].state==LILT_PRESENTATION_ENDED) return MAX(v,a);
    if (t[1].state==LILT_PRESENTATION_ENDED) return MAX(v,a);
    return MIN(v,a);
}

LiltPresentationState lilt_split_tick(LiltSplit *p,gint64 now,LiltSplitPresentation *out) {
    if (out) *out=(LiltSplitPresentation){.media.frame_us=-1};
    if (!p || !out) {
        if (out) out->media.error="Missing split presenter.";
        return LILT_PRESENTATION_FAILED;
    }
    if (now<=0) now=g_get_monotonic_time();
    Track t[2];
    if (p->failed || !snapshot(p,t)) goto failed;
    LiltPresentation *v=&t[0].view,*a=&t[1].view;
    if (v->buffered_until_us && a->buffered_until_us) p->started=TRUE;
    gint64 end=horizon(p,t);
    guint peak=a->peak;
    if (!p->paused && p->last && now>p->last && p->position<end) {
        gint64 elapsed=MIN(now-p->last,250000);
        p->position+=MIN(elapsed,end-p->position);
        if (!snapshot(p,t)) goto failed;
        peak=MAX(peak,a->peak);
        end=horizon(p,t);
    }
    if (!p->paused && p->position<end) p->last=MAX(now,p->last);
    else p->last=0;
    out->need_video=v->need_bytes;
    out->need_audio=a->need_bytes;
    out->video_us=v->position_us;
    out->audio_us=a->position_us;
    out->video_until_us=v->buffered_until_us;
    out->audio_until_us=a->buffered_until_us;
    out->video_ended=t[0].state==LILT_PRESENTATION_ENDED;
    out->audio_ended=t[1].state==LILT_PRESENTATION_ENDED;
    out->media=(LiltPresentation){
        .position_us=p->position,.frame_us=-1,.buffered_until_us=end,
        .samples=a->samples,.peak=peak,.queued_frames=v->queued_frames,
        .queued_samples=a->queued_samples,.need_bytes=v->need_bytes||a->need_bytes
    };
    if (p->started && p->position>=p->delay[0] && v->pixels) {
        out->media.pixels=v->pixels;
        out->media.width=v->width;
        out->media.height=v->height;
        out->media.stride=v->stride;
        out->media.frame_us=v->frame_us+p->delay[0];
        out->media.frames=v->frames;
    }
    p->ended=out->video_ended && out->audio_ended;
    if (p->ended) return LILT_PRESENTATION_ENDED;
    if (p->paused) return LILT_PRESENTATION_PAUSED;
    if (p->position<end) return LILT_PRESENTATION_PLAYING;
    return out->media.need_bytes ? LILT_PRESENTATION_STARVED : LILT_PRESENTATION_READY;
failed:
    out->media.error=p->error;
    return LILT_PRESENTATION_FAILED;
}

void lilt_split_free(LiltSplit *p) {
    if (!p) return;
    for (int i=0;i<2;i++) lilt_presenter_free(p->track[i]);
    g_free(p);
}
