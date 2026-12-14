#ifndef LILT_STREAM_H
#define LILT_STREAM_H
#include <gio/gio.h>
#include <cairo.h>
#include "media/inline_video.h"
#include "script_action.h"
/* Owner calls on GTK main. Decoder is adopted by stream_new and lives on the
 * worker pool. Destruction detaches the owner's callbacks synchronously. */
typedef struct Stream Stream;
typedef void (*StreamChange)(gpointer user,const char *message);
Stream *stream_new(LiltVideo *decoder,StreamChange notify,gpointer user);
typedef struct LiltFeed LiltFeed;
Stream *stream_progressive(LiltFeed *q,StreamChange notify,gpointer user,GError **err);
gboolean stream_is_progressive(const Stream *s);
gboolean stream_starved(const Stream *s);
/* Decoded, clocked PCM samples consumed on a muted split-track stream. */
guint stream_timed_samples(const Stream *s);
void stream_close(Stream *s);
void stream_toggle(Stream *s);
/* Muted by default; only call with FALSE on explicit native user action.
 * Missing output or an unavailable track returns to muted playback. */
void stream_set_muted(Stream *s,gboolean muted);
gboolean stream_muted(const Stream *s);
void stream_pause(Stream *s);
void stream_seek(Stream *s,gint64 target_us);
gboolean stream_playing(const Stream *s);
ScriptPlayback stream_snapshot(const Stream *s);
gint64 stream_position(const Stream *s);
gint64 stream_duration(const Stream *s);
/* Seek bar spans the decoded prefix until a real duration is available. */
gint64 stream_extent(const Stream *s);
void stream_paint(Stream *s,cairo_t *cr,double x,double y,double w,double h);
#endif
