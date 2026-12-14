#ifndef LILT_RECORD_H
#define LILT_RECORD_H
#include <gtk/gtk.h>
typedef struct Recorder Recorder;
typedef gboolean (*RecordDraw)(gpointer data,cairo_t *cr,int width,int height);
typedef void (*RecordDone)(gpointer data,guint frames,guint skipped,const char *error);
/* Draw callbacks run on the caller's UI context. Each job publishes a fresh
 * file only after the encoder has finished and never overwrites an old file. */
Recorder *record_start(const char *path,int width,int height,RecordDraw draw,
                       RecordDone done,gpointer data,GError **err);
void record_stop(Recorder *r);
#endif
