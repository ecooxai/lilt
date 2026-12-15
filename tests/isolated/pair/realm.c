#define _GNU_SOURCE
#include "wire.h"
#include "tests/observer/observe.h"
#ifndef LILT_ISOLATED_ENTRY
#error disconnected test realm only
#endif
extern ObserverResult *trial_metrics;
extern Outcome *pair_trace;
static unsigned active,pending,thrown;
#ifdef LILT_PAIR_ADMISSION
/* The independent test interpreter observes the actual failing
 * .prototype read. Keep only one boolean: was its receiver tracked to
 * an absent indexed Window property via an ordinary local slot?
 * No key or exception text leaves this image. The pinned flow observer
 * clears its disposition at JS_Throw; freeze before formatting errors. */
static unsigned observed,at_throw,turn_slot;
void lilt_flow_record(unsigned code){
    enum { LOCAL_MISS=(1u<<8)|229u };
    observed=active&&code==LOCAL_MISS;
    turn_slot=active;
}
#endif

static void pair_begin(unsigned i,unsigned kind){
    Outcome *r=pair_trace;
    if(active||i>=r->slots||r->turn[i].end||r->turn[i].start){
        r->ambiguous=1;
        return;
    }
    uint32_t phase=kind==CLASSIC_SYNC?EARLY:kind==CLASSIC_DEFER?POST_PARSE:ASYNC;
    if(phase!=r->turn[i].phase)r->ambiguous=1;
    r->turn[i].start=++r->attempts;
    active=i+1;pending=thrown=0;
#ifdef LILT_PAIR_ADMISSION
    observed=at_throw=turn_slot=0;
#endif
}
static void pair_pending(unsigned i){
    if(active!=i+1||pending)pair_trace->ambiguous=1;
#ifdef LILT_PAIR_ADMISSION
    at_throw=observed&&active==turn_slot;
    observed=0;
#endif
    pending=1;
}
/* The normal entry error reporter already obtains this message. Only use
 * a finite family while handling a synchronous throw. No second conversion,
 * getter, source scan or general claim that an undefined receiver is global. */
static void entry_classify(const char *message){
    if(!active||!pending||thrown){
        pair_trace->ambiguous=1;
        return;
    }
    pending=0;thrown=1;
    Turn *row=&pair_trace->turn[active-1];
#ifdef LILT_PAIR_ADMISSION
    (void)message; /* no message match, not even as fallback */
    row->family=at_throw?PROPERTY_READ:OTHER_ISSUE;
    at_throw=0;
#else
    row->family=(strstr(message,"prototype")&&strstr(message,"undefined"))?
                PROPERTY_READ:OTHER_ISSUE;
#endif
}
static void pair_end(unsigned i,int status){
    if(active!=i+1||pending||status||i>=pair_trace->slots){
        pair_trace->ambiguous=1;
        return;
    }
    pair_trace->turn[i].end=thrown?FAILED:RETURNED;
    active=pending=thrown=0;
}
#include "tests/observer/realm.c"
