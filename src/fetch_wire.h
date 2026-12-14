#ifndef LILT_FETCH_WIRE_H
#define LILT_FETCH_WIRE_H
#include <stdint.h>
/* Parent and sandbox have separate ABI builds for the bounded fetch trial.
 * GET without credentials or arbitrary headers. A range is a parsed finite
 * pair of unsigned byte offsets, never an unvalidated header string.
 * The opaque document_id and strictly ascending id belong to this channel. */
enum { TRIAL_OPERATIONS=8, TRIAL_RESOURCE=16384, TRIAL_URL=1024,
       TRIAL_PROGRAMS=4, TRIAL_SCRIPT_MAX=1024*1024,
       TRIAL_RANGES=32, TRIAL_WINDOW=128*1024, TRIAL_TOTAL=TRIAL_RANGES*TRIAL_WINDOW,
       TRIAL_ALL=TRIAL_OPERATIONS+TRIAL_PROGRAMS+TRIAL_RANGES,
       TRIAL_GET=1, TRIAL_END=2, TRIAL_SCRIPT=3, TRIAL_RANGE=4 };
typedef struct {
    uint64_t document_id;
    uint32_t abi,id,kind,step,cors,first,last;
    char target[TRIAL_URL],integrity[1025];
} TrialQuery;
typedef struct {
    uint64_t document_id;
    uint32_t abi,id,status,bytes,redirected,step,cors,kind,total;
    char url[TRIAL_URL],mime[96],etag[96],data[TRIAL_WINDOW+1];
} TrialResult;
static inline int trial_range_ok(uint32_t first,uint32_t last){
    return first<=last&&last<TRIAL_TOTAL&&last-first<TRIAL_WINDOW;
}
#endif
