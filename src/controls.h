#ifndef LILT_CONTROLS_H
#define LILT_CONTROLS_H
#include "lilt.h"
typedef enum {
    FIELD_NONE,FIELD_TEXT,FIELD_AREA,FIELD_CHECK,FIELD_RADIO,FIELD_SUBMIT,FIELD_RESET,
    FIELD_SELECT,FIELD_HIDDEN,FIELD_UNSUPPORTED,FIELD_VIDEO,FIELD_BUTTON
} Field;
Field field_kind(const Node *n);
Node *field_at(Document *doc,double x,double y);
gboolean field_disabled(const Node *n);
gboolean field_readonly(const Node *n);
gboolean field_checked(const Node *n);
gboolean field_has(const Node *n,const char *name);
const char *field_value(const Node *n);
char *field_label(const Node *n);
void field_change(Node *n,const char *value);
void field_toggle(Document *doc,Node *n);
void field_reset(Document *doc,Node *trigger);
char *form_target(Document *doc,Node *which,GError **error);
char *video_target(Document *doc,Node *which,GError **error);
Response *fetch_clip(const char *owner,const char *url,GCancellable *cancel,GError **error);
gboolean clip_source_allowed(const char *url);
gboolean same_origin(const char *a,const char *b);
gboolean safe_child(const char *owner,const char *child);
#endif
