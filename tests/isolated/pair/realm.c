#define _GNU_SOURCE
#include "wire.h"
#include "tests/observer/observe.h"
#ifndef LILT_ISOLATED_ENTRY
#error disconnected test realm only
#endif
extern ObserverResult *trial_metrics;
extern Outcome *pair_trace;
static unsigned active,pending,thrown;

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
}
static void pair_pending(unsigned i){
    if(active!=i+1||pending)pair_trace->ambiguous=1;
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
    row->family=(strstr(message,"prototype")&&strstr(message,"undefined"))?
                PROPERTY_READ:OTHER_ISSUE;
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
