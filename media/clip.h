#ifndef LILT_PREVIEW_CLIP_H
#define LILT_PREVIEW_CLIP_H
#include <gio/gio.h>
#include <stdio.h>
#include "source.h"

/* The native picker owns the only path. Decoding receives an already verified
 * local stream, never a URL, extension or command-line fragment. */
gboolean lilt_clip_decode(FILE *file, guint64 size, LiltTrack *track,
                          GCancellable *cancel, GError **err);
gboolean lilt_track_load(LiltTrack *track, LiltKind kind, const char *path,
                         GCancellable *cancel, GError **err);
#endif
