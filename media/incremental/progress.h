#ifndef LILT_PROGRESS_H
#define LILT_PROGRESS_H
#include <gio/gio.h>

/* Single owner, off the GTK thread. The caller authorizes the local document
 * and playback gesture before creating this object. Audio means decoded PCM
 * only. This API never opens a speaker, microphone, camera or file. */
typedef struct LiltProgress LiltProgress;
typedef enum {
    LILT_PROGRESS_ERROR=-1, LILT_PROGRESS_TIMEOUT, LILT_PROGRESS_NEED_BYTES,
    LILT_PROGRESS_PAUSED, LILT_PROGRESS_FRAME, LILT_PROGRESS_PCM, LILT_PROGRESS_END
} LiltProgressStatus;
typedef struct {
    const guint8 *data;   /* borrowed until next poll or destruction */
    gsize size;
    gint64 pts_us;        /* packet-order events; monotonic within each track */
    guint width, height;  /* FRAME: Cairo RGB24, tightly packed, native endian */
    guint samples;        /* PCM: mono signed 16-bit LE at 24000 Hz */
} LiltProgressEvent;

LiltProgress *lilt_progress_new(const char *mime,gboolean audio,GError **err);
/* All-or-nothing append. On WOULD_BLOCK, consume events before retrying.
 * Split appends into pieces no larger than lilt_progress_capacity(). */
gsize lilt_progress_capacity(const LiltProgress *p);
gboolean lilt_progress_append(LiltProgress *p,const guint8 *data,gsize n,GError **err);
gboolean lilt_progress_finish(LiltProgress *p,GError **err);
void lilt_progress_pause(LiltProgress *p,gboolean paused);
/* Wait at most timeout_ms (0..2000); NEED_BYTES is explicit decoder demand,
 * not a timer. A paused poll does not send input or advance the event queue. */
LiltProgressStatus lilt_progress_next(LiltProgress *p,LiltProgressEvent *out,
                                      guint timeout_ms,GError **err);
void lilt_progress_free(LiltProgress *p);
#endif
