#ifndef LILT_MSE_H
#define LILT_MSE_H
#include <gio/gio.h>
#include "types.h"

/* Single owner, one muxed video stream. No URL, device or implicit playback.
 * The host retains document authorization and chooses when to start decoding. */
typedef struct LiltMse LiltMse;
gboolean lilt_mse_supported(const char *type);
LiltMse *lilt_mse_new(const char *type,GError **err);
gboolean lilt_mse_append(LiltMse *b,const guint8 *bytes,gsize n,GError **err);
/* Successful end seals the buffer; caller owns the returned full reference. */
GBytes *lilt_mse_end(LiltMse *b,GError **err);
void lilt_mse_reset(LiltMse *b);
void lilt_mse_free(LiltMse *b);
const char *lilt_mse_mime(const LiltMse *b);
gsize lilt_mse_size(const LiltMse *b);
guint lilt_mse_segments(const LiltMse *b);
/* Borrowed validated prefix until the next append, reset or end. */
const guint8 *lilt_mse_prefix(const LiltMse *b,gsize *available);
#endif
