#ifndef LILT_ORIGIN_H
#define LILT_ORIGIN_H
#include <glib.h>
#define LILT_MAX_URI 8192

/* Tuple and opaque origin model:
 * https://html.spec.whatwg.org/multipage/browsers.html#concept-origin
 * This browser admits only HTTP(S) tuple origins. The empty tuple denotes
 * an opaque origin. The nonzero document ID is independent of its tuple. */
typedef struct {
    guint64 document_id;
    char tuple[320];
} LiltOrigin;
gboolean origin_authority(const char *url,char *out,gsize limit);
void origin_init(LiltOrigin *out,const char *url);
gboolean origin_same(const LiltOrigin *a,const LiltOrigin *b);
gboolean origin_allows(const LiltOrigin *site,const char *url);
gboolean same_origin(const char *a,const char *b);
const char *origin_string(const LiltOrigin *site);
#endif
