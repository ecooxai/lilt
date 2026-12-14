#ifndef LILT_INLINE_VIDEO_H
#define LILT_INLINE_VIDEO_H

#include <glib.h>

/* Caller enforces user gesture and source policy. The decoder sees only a
 * referenced byte snapshot, and never opens paths or initiates network I/O.
 * Use one worker thread per instance. No GTK context or widgets are required. */
typedef struct LiltVideo LiltVideo;
typedef struct {
    const guint8 *pixels; /* Opaque Cairo RGB24; valid until next/seek/free. */
    int width, height, stride;
    gint64 pts_us;        /* Relative presentation time in microseconds. */
} LiltFrame;

LiltVideo *lilt_video_open(GBytes *bytes, const char *mime, GError **err);
/* 1: frame, 0: end of stream, -1: error. EOF and errors clear *out. */
int lilt_video_next(LiltVideo *v, LiltFrame *out, GError **err);
/* Next call returns the first available frame at or after target_us, or EOF. */
gboolean lilt_video_seek(LiltVideo *v, gint64 target_us, GError **err);
/* Metadata duration, or -1 if unknown. Thread-safe cancellation is terminal:
 * cancel from another thread, then wait for the worker before calling free. */
gint64 lilt_video_duration_us(const LiltVideo *v);
void lilt_video_cancel(LiltVideo *v);
void lilt_video_free(LiltVideo *v);

#endif
