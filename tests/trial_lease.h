#ifndef LILT_TRIAL_LEASE_H
#define LILT_TRIAL_LEASE_H
/* Test-only. One immutable origin and transport identity per subprocess.
 * Neither event I/O nor the host network broker retains a live DOM pointer. */
#include "src/lilt.h"
#include "src/fetch_wire.h"
typedef struct {
    LiltOrigin origin;
    char *url,*agent,*peer;
    GTlsDatabase *authority;
    gboolean allow_connect;
    unsigned requests,next_step;
} TrialLease;
#define TRIAL_LEASE "lilt-private-lease"
gboolean trial_bind(const Document *doc,GSubprocess *proc);
void trial_answer(const TrialLease *lease,const TrialQuery *q,TrialResult *out,GCancellable *cancel);
#endif
