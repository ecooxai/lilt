#ifndef LILT_ISOLATED_LOOKUP_H
#define LILT_ISOLATED_LOOKUP_H
#if !defined(LILT_ISOLATED_ENTRY) || !defined(LILT_BUNDLE_FRAME) || defined(LILT_TEST_NETWORK)
#error "Optional missing-interface counters belong only to the disconnected entry observer"
#endif
/* Only fixed, predeclared interface labels. No JS calls or property changes.
 * A recent absent global is a correlation, NOT a proven constructor owner. */
static const char *const interfaces[]={
#include "interfaces.inc"
};
_Static_assert(G_N_ELEMENTS(interfaces)<=240,"Diagnostic scope");
static struct {
    uint32_t dispatch,tick,last,ordinal,prototype,gap;
    unsigned counts[G_N_ELEMENTS(interfaces)];
} lookups;
void lilt_lookup_step(void){
    if(!trial_metrics)return;
    if(lookups.dispatch!=trial_metrics->attempted){
        memset(&lookups,0,sizeof lookups);
        lookups.dispatch=trial_metrics->attempted;
    }
    if(lookups.tick!=UINT32_MAX)lookups.tick++;
    if(lookups.tick==UINT32_MAX)lookups.ordinal=0;
}
void lilt_window_absent(const unsigned char *bytes,unsigned length){
    if(!lookups.dispatch||!length||length>32||bytes[0]<'A'||bytes[0]>'Z')return;
    for(unsigned i=0;i<G_N_ELEMENTS(interfaces);i++){
        if(strlen(interfaces[i])!=length||memcmp(bytes,interfaces[i],length))continue;
        if(lookups.counts[i]<UINT32_MAX)lookups.counts[i]++;
        lookups.last=lookups.tick;lookups.ordinal=i+1;return;
    }
}
void lilt_undefined_prototype(void){
    lookups.prototype=lookups.ordinal;
    lookups.gap=lookups.tick-lookups.last;
}
static unsigned missing_standard(unsigned *frame){
    unsigned key=lookups.prototype;lookups.prototype=0;
    if(lookups.dispatch!=trial_metrics->attempted||!key||!lookups.counts[key-1])return 0;
    *frame=lookups.gap<=6?4:5;
    return key;
}
#endif
