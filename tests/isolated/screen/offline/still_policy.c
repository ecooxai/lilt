/* Preserve the shared engine's CSP implementation. A record with a closed
 * (over-budget) policy is not sufficient evidence for a static preview. */
#ifndef LILT_SEALED_STILL
#error still policy is only for the independent one-frame image
#endif
#include "src/policy.c"
gboolean still_policy_complete(const Document *d){
    return d&&d->policy&&d->policy->count&&!d->policy->closed;
}
