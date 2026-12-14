#ifndef LILT_REPLAY_H
#define LILT_REPLAY_H
#include "../incremental/presenter.h"

/* Owner-thread adapter for authorized local synthetic byte streams. No URLs,
 * hardware capture, audio output or implicit document permission. */
typedef struct LiltReplay LiltReplay;
typedef struct {
    LiltPresentation media; /* borrowed until the next tick/free */
    gboolean seeking,paused,need_video,need_audio;
    gint64 target_us;      /* -1 when no seek is pending */
    gint64 video_until_us,audio_until_us; /* split: local track horizons */
    guint generation;      /* increments on a completed seek or replay */
    guint64 played_samples; /* samples clocked outside seek catch-up */
} LiltReplayView;

LiltReplay *lilt_replay_new(const char *mime,gboolean dummy_pcm,GError **err);
LiltReplay *lilt_replay_new_split(const char *video_type,const char *audio_type,
                                  gint64 audio_offset_us,GError **err);
/* audio=FALSE for a muxed stream or a separate video stream. */
gsize lilt_replay_capacity(LiltReplay *p,gboolean audio);
gboolean lilt_replay_append(LiltReplay *p,gboolean audio,const guint8 *data,gsize n,
                             GError **err);
/* Retains a single reference per distinct GBytes; repeated offsets into
 * the original bounded allocation avoid cumulative replay cache copies. */
gboolean lilt_replay_append_bytes(LiltReplay *p,gboolean audio,GBytes *owner,
                                   gsize offset,gsize n,GError **err);
gboolean lilt_replay_finish(LiltReplay *p,gboolean audio,GError **err);
void lilt_replay_pause(LiltReplay *p,gboolean paused);
/* Seek preserves pause state. Restart seeks to the beginning and resumes.
 * These queue commands. Keep ticking when paused or waiting for new input. */
gboolean lilt_replay_seek(LiltReplay *p,gint64 target_us,GError **err);
gboolean lilt_replay_restart(LiltReplay *p,GError **err);
LiltPresentationState lilt_replay_tick(LiltReplay *p,gint64 now_us,LiltReplayView *out);
/* Retained, previously decoded contiguous prefix [start,end) in microseconds.
 * Estimated from presentation horizons, not a byte percentage or duration. */
gboolean lilt_replay_range(const LiltReplay *p,gint64 *start_us,gint64 *end_us);
void lilt_replay_free(LiltReplay *p);
#endif
