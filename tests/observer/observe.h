#ifndef LILT_OBSERVER_H
#define LILT_OBSERVER_H
#include <stdint.h>
#include "src/script_wire.h"
enum {
    OBS_READY=0x4f425231u, OBS_MAGIC=0x4f424931u, OBS_DONE=0x4f424f31u,
#if defined(LILT_BUNDLE_FRAME)
    OBS_VERSION=5,
#elif defined(LILT_SCAN_FRAME)
    OBS_VERSION=3,
#elif defined(LILT_ENTRY_FRAME)
    OBS_VERSION=2,
#else
    OBS_VERSION=1,
#endif
#ifdef LILT_BUNDLE_FRAME
    MAX_TRANSCRIPT=12*1024*1024, MAX_ASSETS=8,
#else
    MAX_TRANSCRIPT=2*1024*1024, MAX_ASSETS=8,
#endif
    OBS_OK=0, OBS_MALFORMED, OBS_UNPINNED, OBS_POLICY, OBS_REJECTED
};
/* Host byte order; the fixture runner and worker execute on the same host.
 * The result intentionally cannot carry a title, console text or paths. */
typedef struct {
    uint32_t magic,version,bytes,count;
} ObserverInput;
typedef struct {
    uint32_t magic,status,candidates,accepted,missing,denied,faults,marker;
#if defined(LILT_SCAN_FRAME)
    uint32_t open_end[8];
#elif defined(LILT_ENTRY_FRAME)
    uint32_t attempted,issue_index,issue_kind,mutations,video_nodes,link_nodes,commit_stage,entry_nodes;
#ifdef LILT_BUNDLE_FRAME
    /* Up to eight numeric-only compatibility hints. No stack, text or URL. */
    uint32_t reports[8];
#endif
#endif
} ObserverResult;
#ifdef LILT_BUNDLE_FRAME
_Static_assert(sizeof(ObserverInput)==16&&sizeof(ObserverResult)==96,"isolated bundle ABI");
#elif defined(LILT_ENTRY_FRAME)
_Static_assert(sizeof(ObserverInput)==16&&sizeof(ObserverResult)==64,"entry ABI");
#else
_Static_assert(sizeof(ObserverInput)==16&&sizeof(ObserverResult)==32,"observer ABI");
#endif
int run_realm(const ScriptPage *,const ProgramInfo *,const char *const *,ScriptPage **);
void observe_transcript(const unsigned char *,const ObserverInput *,ObserverResult *);
#endif
