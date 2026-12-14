#ifndef LILT_FETCH_WIRE_H
#define LILT_FETCH_WIRE_H
#include <stdint.h>
/* Parent and sandbox have separate ABI builds for the bounded fetch trial.
 * A request contains no method/body/headers/cookies: GET without credentials.
 * The opaque document_id and strictly ascending id belong to this channel. */
enum { TRIAL_OPERATIONS=8, TRIAL_RESOURCE=16384, TRIAL_URL=1024, TRIAL_GET=1, TRIAL_END=2 };
typedef struct {
    uint64_t document_id;
    uint32_t abi,id,kind,step,cors;
    char target[TRIAL_URL];
} TrialQuery;
typedef struct {
    uint64_t document_id;
    uint32_t abi,id,status,bytes,redirected,step,cors;
    char url[TRIAL_URL],mime[96],data[TRIAL_RESOURCE+1];
} TrialResult;
#endif
