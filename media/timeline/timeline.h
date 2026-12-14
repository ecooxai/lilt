#ifndef LILT_TIMELINE_H
#define LILT_TIMELINE_H
#include <glib.h>

#define LILT_TIMELINE_MAX_BYTES (4u*1024u*1024u)
#define LILT_TIMELINE_MAX_RANGES 64
enum { LILT_TIMELINE_VIDEO=1, LILT_TIMELINE_AUDIO=2 };
typedef struct { gint64 start_us, end_us; } LiltTimeRange;
typedef struct {
    guint count;
    LiltTimeRange ranges[LILT_TIMELINE_MAX_RANGES];
} LiltRanges;
typedef struct {
    guint tracks;
    LiltRanges video, audio, buffered;
} LiltTimeline;

/* Bounded, stateless snapshot. Pass a borrowed prefix from lilt_mse_prefix()
 * or a sealed buffer. A trailing partial unit contributes no samples. An
 * empty prefix resets the snapshot. FALSE means unsupported: out is empty.
 * Times are half-open microseconds, not duration/seekability guarantees. */
gboolean lilt_timeline_scan(const guint8 *prefix,gsize length,LiltTimeline *out);
/* Inputs are sorted, normalized ranges; out can alias either input.
 * window shifts by offset then clips to [start_us,end_us). */
gboolean lilt_ranges_intersect(const LiltRanges *a,const LiltRanges *b,LiltRanges *out);
gboolean lilt_ranges_window(const LiltRanges *src,gint64 offset_us,gint64 start_us,
                            gint64 end_us,LiltRanges *out);
#endif
