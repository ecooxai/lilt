#ifndef LILT_OBSERVER_H
#define LILT_OBSERVER_H
#include <stdint.h>
#include "src/script_wire.h"
enum {
    OBS_READY=0x4f425231u, OBS_MAGIC=0x4f424931u, OBS_DONE=0x4f424f31u,
    OBS_VERSION=1, MAX_TRANSCRIPT=2*1024*1024, MAX_ASSETS=8,
    OBS_OK=0, OBS_MALFORMED, OBS_UNPINNED, OBS_POLICY, OBS_REJECTED
};
/* Host byte order; the fixture runner and worker execute on the same host.
 * The result intentionally cannot carry a title, console text or paths. */
typedef struct {
    uint32_t magic,version,bytes,count;
} ObserverInput;
typedef struct {
    uint32_t magic,status,candidates,accepted,missing,denied,faults,marker;
} ObserverResult;
_Static_assert(sizeof(ObserverInput)==16&&sizeof(ObserverResult)==32,"observer ABI");
int run_realm(const ScriptPage *,const ProgramInfo *,const char *const *,ScriptPage **);
void observe_transcript(const unsigned char *,const ObserverInput *,ObserverResult *);
#endif
