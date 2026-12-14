#ifndef LILT_GRANT_H
#define LILT_GRANT_H
#include <gtk/gtk.h>

enum {
    LILT_GRANT_BLUE = 1,
    LILT_GRANT_BLACK = 2,
    LILT_GRANT_SILENCE = 4
};

/* Main thread only. Keep one zero-initialized in-memory value per tab.
 * Never trust a document-supplied URL, ID or flags. The browser owns all
 * three; only the result of lilt_grant_flags() belongs in a script message. */
typedef struct {
    guint64 doc_id, revision;
    guint flags;
    guint8 url_digest[32];
} LiltGrant;

guint lilt_grant_available(void);
/* Call only after an explicit native gesture on an authorized local script
 * tab. Pass a temporary value and revalidate the tab and document after the
 * nested modal loop returns. A zero result leaves that temporary value empty. */
guint lilt_grant_prompt(GtkWindow *parent, LiltGrant *out, const char *url, guint64 doc_id);
guint lilt_grant_flags(const LiltGrant *grant, const char *url, guint64 doc_id);
void lilt_grant_revoke(LiltGrant *grant);
/* On a Studio transition withdraw previously delivered flags and stop active
 * synthetic tracks. Revoke explicitly on navigation, reload, close or opt-out.
 * Disconnect the observer before releasing user data. */
gulong lilt_grant_watch(void (*changed)(gpointer), gpointer data);
void lilt_grant_unwatch(gulong id);
#endif
