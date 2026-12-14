#ifndef LILT_DOCUMENT_LOADER_H
#define LILT_DOCUMENT_LOADER_H
#include "lilt.h"
Document *document_load(Response *response,GCancellable *cancel,GError **err);
#endif
