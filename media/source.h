#ifndef LILT_SOURCE_H
#define LILT_SOURCE_H
#include <glib.h>

/* Local synthetic tracks only; no website binding, physical device or permission grants.
 * Supply elapsed monotonic time in microseconds and a preallocated packed RGB buffer.
 * The caller must select the file through the trusted native UI, not via a web URL.
 * Single-owner, not threadsafe. Clear discards the decoded clip and its filename. */
typedef enum {
    LILT_TRACK_OFF, LILT_BLUE, LILT_DARK, LILT_SILENT, LILT_Y4M, LILT_WAV
} LiltKind;
typedef struct {
    LiltKind kind;
    GBytes *clip;
    gchar *name;
    guint w, h, fps_num, fps_den, count, rate, channels;
} LiltTrack;
#define LILT_VIDEO_WIDTH 320
#define LILT_VIDEO_HEIGHT 180
#define LILT_RGB_BYTES (3 * LILT_VIDEO_WIDTH * LILT_VIDEO_HEIGHT)

void lilt_track_clear(LiltTrack *track);
void lilt_track_set(LiltTrack *track, LiltKind mode);
gboolean lilt_track_file(LiltTrack *track, LiltKind kind, const char *path, GError **err);
gboolean lilt_video_read(const LiltTrack *track, guint64 us, guint8 rgb[LILT_RGB_BYTES]);
/* Signed mono samples at track->rate Hz; start in samples. */
gboolean lilt_audio_read(const LiltTrack *track, guint64 start, gint16 *samples, gsize n);

#endif
