#ifndef LILT_PRESENTER_H
#define LILT_PRESENTER_H
#include <gio/gio.h>

/* Single owner thread. new() starts a private poller; input, pause and tick
 * never wait for decoder I/O. free() is the cancellation/join boundary.
 * The caller must already have authorized this local document and gesture. */
typedef struct LiltPresenter LiltPresenter;
typedef enum {
    LILT_PRESENTATION_READY,
    LILT_PRESENTATION_PLAYING,
    LILT_PRESENTATION_STARVED,
    LILT_PRESENTATION_PAUSED,
    LILT_PRESENTATION_ENDED,
    LILT_PRESENTATION_FAILED
} LiltPresentationState;
typedef struct {
    const guint8 *pixels; /* nullable Cairo RGB24, borrowed until tick/free */
    guint width,height,stride;
    gint64 position_us,frame_us,buffered_until_us; /* frame_us=-1 before first */
    guint frames,samples,peak; /* advanced frames, consumed samples, tick peak */
    guint queued_frames,queued_samples;
    gboolean need_bytes; /* decoder demand; buffered playback can continue */
    const char *error;   /* on FAILED only; valid until free */
} LiltPresentation;

/* dummy_pcm=TRUE enables a bounded sample-counting sink only. No device I/O. */
LiltPresenter *lilt_presenter_new(const char *mime,gboolean dummy_pcm,GError **err);
gsize lilt_presenter_capacity(LiltPresenter *p);
gboolean lilt_presenter_append(LiltPresenter *p,const guint8 *data,gsize n,GError **err);
gboolean lilt_presenter_finish(LiltPresenter *p,GError **err);
void lilt_presenter_pause(LiltPresenter *p,gboolean paused);
/* Zero uses g_get_monotonic_time(). Otherwise pass a positive monotonic
 * timestamp in microseconds. Tick every 16–33 ms, even while starved. */
LiltPresentationState lilt_presenter_tick(LiltPresenter *p,gint64 now_us,
                                           LiltPresentation *out);
void lilt_presenter_free(LiltPresenter *p);
#endif
