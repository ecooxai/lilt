#ifndef LILT_SPLIT_PROGRESS_H
#define LILT_SPLIT_PROGRESS_H
#include "../incremental/presenter.h"

/* Local, caller-authorized byte streams only. The audio sink counts samples
 * in memory; it never opens devices. All API calls have one owner thread. */
typedef struct LiltSplit LiltSplit;
typedef struct {
    LiltPresentation media; /* borrowed video until next tick/free */
    gboolean need_video,need_audio;
    gint64 video_us,audio_us; /* track-local clocks, excluding initial delay */
    gint64 video_until_us,audio_until_us; /* local decoded horizons */
    gboolean video_ended,audio_ended;
} LiltSplitPresentation;

/* Positive offset delays audio; negative delays video. Range ±5 seconds. */
LiltSplit *lilt_split_new(const char *video_type,const char *audio_type,
                          gint64 audio_offset_us,GError **err);
gsize lilt_split_capacity(LiltSplit *p,gboolean audio);
gboolean lilt_split_append(LiltSplit *p,gboolean audio,const guint8 *data,gsize n,
                           GError **err);
gboolean lilt_split_finish(LiltSplit *p,gboolean audio,GError **err);
void lilt_split_pause(LiltSplit *p,gboolean pause);
/* Supply a positive monotonic time in microseconds or zero for the real
 * clock. Tick every 16–33 ms. Feed each track without waiting on the other. */
LiltPresentationState lilt_split_tick(LiltSplit *p,gint64 now_us,LiltSplitPresentation *out);
void lilt_split_free(LiltSplit *p);
#endif
