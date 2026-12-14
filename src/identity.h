#ifndef LILT_IDENTITY_H
#define LILT_IDENTITY_H
#include <glib.h>
#define LILT_UA_LENGTH 512
const char *ua_default(void);
const char *ua_current(void);
char *ua_read(void);
gboolean ua_save(const char *value,GError **err);
void ua_begin(void);
void ua_end(void);
#endif

