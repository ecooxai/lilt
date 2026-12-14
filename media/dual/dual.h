#ifndef LILT_DUAL_H
#define LILT_DUAL_H
#include <gio/gio.h>

#define LILT_DUAL_MAX_BYTES (4u * 1024u * 1024u)
#define LILT_DUAL_MAX_OFFSET_US 5000000

/* Single blocking operation: call off the UI thread after source authorization.
 * Both complete inputs must use the same container, video/mp4 or video/webm.
 * Positive offset delays audio in the mux timeline, negative delays video.
 * The caller owns the returned GBytes; original inputs remain unchanged. */
GBytes *lilt_dual_mux(GBytes *video, GBytes *audio, const char *mime,
                       gint64 audio_offset_us, GCancellable *cancel, GError **err);
#endif
