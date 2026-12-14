#ifndef LILT_PAGE_SOURCE_H
#define LILT_PAGE_SOURCE_H
#include "lilt.h"
#include <libsoup/soup.h>

/* One navigation on its worker thread. Keep the transport and response together,
 * never on the thread itself. Release even when parsing or authorization fails. */
typedef struct {
    SoupSession *session;
    Response *response;
} PageSource;
Response *page_open(PageSource *p,const char *url,GCancellable *cancel,GError **err);
void page_resources(PageSource *p,Document *d,GCancellable *cancel);
void page_close(PageSource *p);
#endif
