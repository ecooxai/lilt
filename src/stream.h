#ifndef LILT_STREAM_H
#define LILT_STREAM_H
#include <gio/gio.h>
#include <cairo.h>
#include "media/inline_video.h"
/* Owner calls on GTK main. Decoder is adopted by stream_new and lives on the
 * worker pool. Destruction detaches the owner's callbacks synchronously. */
typedef struct Stream Stream;
typedef void (*StreamChange)(gpointer user,const char *message);
Stream *stream_new(LiltVideo *decoder,StreamChange notify,gpointer user);
void stream_close(Stream *s);
void stream_toggle(Stream *s);
void stream_pause(Stream *s);
void stream_seek(Stream *s,gint64 target_us);
gboolean stream_playing(const Stream *s);
gint64 stream_position(const Stream *s);
gint64 stream_duration(const Stream *s);
void stream_paint(Stream *s,cairo_t *cr,double x,double y,double w,double h);
#endif
