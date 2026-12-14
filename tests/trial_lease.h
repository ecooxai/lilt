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
    gboolean allow_connect,allow_script;
    unsigned requests,next_step,gets,programs,script_hops;
    gsize script_bytes,get_bytes;
    unsigned script_slots,get_hops,ranges,range_hops;
    gsize range_bytes;
} TrialLease;
#define TRIAL_LEASE "lilt-private-lease"
gboolean trial_bind(const Document *doc,GSubprocess *proc);
GBytes *trial_classic(TrialLease *lease,const TrialQuery *q,TrialResult *out,GCancellable *cancel);
void trial_answer(TrialLease *lease,const TrialQuery *q,TrialResult *out,GCancellable *cancel);
#endif
