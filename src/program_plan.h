#ifndef LILT_PROGRAM_PLAN_H
#define LILT_PROGRAM_PLAN_H
/* Size-only planning for two disconnected wire projections. The caller
 * supplies authoritative lengths for each ordered slot before copying
 * response bodies. No size reservation is a resource grant. */
#include "script_wire.h"
#if !defined(LILT_OFFLINE_SURFACE) || (!defined(LILT_NOMINATION_ONLY) && !defined(LILT_TYPED_FIXTURE))
#error Private projection checks only
#endif
typedef struct {
    uint32_t slots,state_bytes,extent[2],length[SCRIPT_LIMIT];
} LiltProgramPlan;
static inline int plan_script(LiltProgramPlan *p,size_t bytes,int state,int withheld_a){
    if(!p||!bytes||p->slots>=SCRIPT_LIMIT||bytes>=PROGRAM||
       (state&&(withheld_a||bytes>STATE_ITEM||bytes>STATE_TOTAL-p->state_bytes)))return 0;
    uint32_t packed=(uint32_t)bytes+1;
    if(p->extent[1]>PROGRAM-packed||(!withheld_a&&p->extent[0]>PROGRAM-packed))return 0;
    p->length[p->slots++]=(uint32_t)bytes;
    if(state)p->state_bytes+=(uint32_t)bytes;
    p->extent[1]+=packed;
    if(!withheld_a)p->extent[0]+=packed;
    return 1;
}
#endif
