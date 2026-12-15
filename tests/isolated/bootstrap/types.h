#ifndef LILT_BOOTSTRAP_TYPES_H
#define LILT_BOOTSTRAP_TYPES_H
#include <glib.h>
#include <stdint.h>
enum { BOOT_ID=0x42535431, PRIVATE_CAP=2<<20, POLICY_COUNT=3, SLOT_COUNT=4 };
typedef struct { uint64_t expires; uint32_t tag[4]; } Token;
typedef struct {
    char *url,*text,*fields[POLICY_COUNT+1];
    uint32_t size,port,count;
} Source;
typedef struct {
    uint32_t stop,slots,packed,attempts,faults,initial,attached,paint,control,actions,ack,changed;
} Outcome;
enum { FINISHED, RECEIPT, POLICY, ORDINAL, INTEGRITY, BUDGET, PACK, SCRIPT, COMMIT, BOUNDS };
_Static_assert(sizeof(Outcome)==48 && sizeof(Token)==24,"private ABI");
int decode_receipt(const unsigned char *,size_t,const Token *,int,Source *);
void release_source(Source *);
int pinned(const Source *,const Source *);
#endif
