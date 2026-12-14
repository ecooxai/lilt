#ifndef LILT_PLAYER_H
#define LILT_PLAYER_H
#include <gtk/gtk.h>
/* Trusted user-selected absolute local files only. No navigations from untrusted pages.
 * TRUE means playback was started. Format/decode errors appear in the player. */
gboolean lilt_player_open(GtkWindow *parent, const char *filename, GError **error);
#endif
