/* Host-only assessor. Input is two already authenticated, completely
 * reaped numeric results; no title, script, identifier or URL is read. */
#include "wire.h"
#include <stdio.h>
#include <string.h>
enum { DISCARD, UNCLEAR, BEFORE_PROVIDER, UNCHANGED, CONSISTENT };
typedef struct {uint32_t target;uint32_t words[2][36];} Evidence;

static int shape(const Outcome *o,unsigned role,unsigned target){
    if(o->magic!=COMPLETE||o->role!=role||!o->example||o->example>127||
       o->slots<4||o->slots>MAX_SLOTS||target<=1||target>=o->slots||
       o->ambiguous>1||o->marker<1||o->marker>2)return 0;
    unsigned attempts=0,errors=0;
    const Turn zero={0};
    for(unsigned i=0;i<MAX_SLOTS;i++){
        const Turn *t=o->turn+i;
        if(i>=o->slots){if(memcmp(t,&zero,sizeof zero))return 0;continue;}
#ifdef LILT_PAIR_ADMISSION
        if(t->phase==STATE_DATA){
            if(t->end!=INERT||t->start||t->family||target==i+1)return 0;
            continue;
        }
#endif
        if(t->phase<EARLY||t->phase>ASYNC)return 0;
        if(role==1&&target==i+1){
            if(t->end!=INERT||t->start||t->family)return 0;
            continue;
        }
        if(t->end==UNREACHED){if(t->start||t->family)return 0;continue;}
        if((t->end!=RETURNED&&t->end!=FAILED)||!t->start||
            t->family>OTHER_ISSUE||((t->end==FAILED)!=!!t->family))return 0;
        errors+=t->end==FAILED;attempts++;
    }
    unsigned order=0;
    const unsigned phases[]={EARLY,ASYNC,POST_PARSE};
    for(unsigned p=0;p<3;p++)for(unsigned i=0;i<o->slots;i++){
        const Turn *t=o->turn+i;
        if(t->phase==phases[p]&&t->start&&t->start!=++order)return 0;
    }
    return attempts==o->attempts&&errors==o->failures;
}
/* Choose once from A in original parser order, before looking at B.
 * A later repaired consumer must never displace the first failure. */
static unsigned select_consumer(const Outcome *a){
    for(unsigned i=0;i<a->slots;i++)
        if(a->turn[i].end==FAILED&&a->turn[i].family==PROPERTY_READ)return i+1;
    return 0;
}
static unsigned decide(const Outcome *a,const Outcome *b,unsigned target,unsigned *ordinal){
    if(!shape(a,1,target))return DISCARD;
    unsigned first=select_consumer(a);
    if(!shape(b,2,target)||a->example!=b->example||a->slots!=b->slots)return DISCARD;
    int veto=a->ambiguous||b->ambiguous||!first;
    for(unsigned i=0;i<a->slots;i++){
        const Turn x=a->turn[i],y=b->turn[i];
        if(x.phase!=y.phase)return DISCARD;
        if(x.phase==ASYNC||x.end==UNREACHED||y.end==UNREACHED)veto=1;
    }
    *ordinal=first;
    if(veto)return UNCLEAR;
    const Turn x=a->turn[first-1],y=b->turn[first-1],added=b->turn[target-1];
    if(added.end!=RETURNED)return UNCLEAR;
    for(unsigned i=0;i<a->slots;i++){
        if(i+1==target||i+1==first)continue;
        const Turn one=a->turn[i],two=b->turn[i];
#ifdef LILT_PAIR_ADMISSION
        if(one.phase==STATE_DATA)continue;
#endif
        if((one.start<x.start)!=(two.start<y.start))return UNCLEAR;
        if(one.start<x.start&&(one.end!=RETURNED||two.end!=RETURNED))return UNCLEAR;
    }
    if(added.start>y.start)
        return y.end==FAILED&&y.family==x.family?BEFORE_PROVIDER:UNCLEAR;
    if(y.end==FAILED)return y.family==x.family?UNCHANGED:UNCLEAR;
    return y.end==RETURNED&&a->marker==1&&b->marker==2?CONSISTENT:UNCLEAR;
}
int main(int argc,char **argv){
    (void)argv;
    Evidence in;Outcome a={0},b={0};uint32_t output[2]={0};
    if(argc!=1||fread(&in,sizeof in,1,stdin)!=1||fgetc(stdin)!=EOF)return 2;
    memcpy(&a,in.words[0],sizeof in.words[0]);memcpy(&b,in.words[1],sizeof in.words[1]);
    output[0]=decide(&a,&b,in.target,output+1);
    return fwrite(output,sizeof output,1,stdout)==1?0:2;
}
