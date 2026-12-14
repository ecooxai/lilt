#ifndef LILT_JS_CHOICE_H
#define LILT_JS_CHOICE_H
#include <glib.h>
typedef enum { SCRIPT_INVALID=0,SCRIPT_QUICKJS=1,SCRIPT_V8=2 } ScriptEngine;
ScriptEngine engine_default(void);
ScriptEngine engine_read(void);
ScriptEngine engine_current(void);
ScriptEngine engine_parse(const char *name);
const char *engine_name(ScriptEngine e);
const char *engine_worker(ScriptEngine e);
gboolean engine_override(const char *name);
gboolean engine_save(ScriptEngine engine,GError **error);
gboolean engine_available(ScriptEngine engine);
gboolean engine_overridden(void);
void engine_begin(void);
void engine_end(void);
#endif
