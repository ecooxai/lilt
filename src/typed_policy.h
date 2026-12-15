#ifndef LILT_TYPED_POLICY_H
#define LILT_TYPED_POLICY_H
#if (defined(LILT_TYPED_FIXTURE)==defined(LILT_TT_PARSE_ONLY)) || defined(LILT_TEST_NETWORK) || defined(LILT_BUNDLE_FRAME) || defined(LILT_OFFLINE_PAIR)
#error Select the isolated sinks or the private header-only checks, never both
#endif
#if defined(LILT_TT_PARSE_ONLY) && (defined(LILT_ENTRY_FRAME) || defined(LILT_ISOLATED_ENTRY) || defined(LILT_OFFLINE_SURFACE) || defined(LILT_V8))
#error Header checks have no scripting entry point
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
enum { TT_LAYERS=16,TT_NAMES=64,TT_NAME=96,TT_BYTES=16384,TT_POLICIES=16,TT_VALUES=96 };
typedef struct {
    unsigned first,count,wild,duplicates;
} TTList;
typedef struct {
    unsigned active,required,lists,names,layers;
    TTList list[TT_LAYERS];
    char name[TT_NAMES][TT_NAME];
} TTProfile;
int tt_compile(TTProfile *out,const char *const *headers,size_t count,const char *nonce);
static inline int tt_valid_name(const char *p){
    if(!p||!*p||strlen(p)>=TT_NAME)return 0;
    for(;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||
        (*p>='0'&&*p<='9')||strchr("-#=_/@.%",*p)))return 0;
    return 1;
}
static inline int tt_admit(const TTProfile *p,const char *name,int duplicate){
    if(!p||!p->active||!tt_valid_name(name)||(!strcmp(name,"default")&&duplicate))return 0;
    for(unsigned i=0;i<p->lists;i++){
        const TTList *l=p->list+i;
        if(duplicate&&!l->duplicates)return 0;
        unsigned match=l->wild;
        for(unsigned j=0;j<l->count;j++)
            if(!strcmp(p->name[l->first+j],name)){match=1;break;}
        if(!match)return 0;
    }
    return 1;
}
#endif
