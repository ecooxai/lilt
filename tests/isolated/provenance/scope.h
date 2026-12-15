#ifndef LILT_PRIVATE_TRANSACTIONS
#define LILT_PRIVATE_TRANSACTIONS
/* These are single-use, private, ephemeral TLS transactions. No address,
 * page-specified request, user file, live site or device selection interface. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <glib.h>
enum { TX_MAGIC=0x50525631, TX_TOTAL=12u<<20, TX_MAX=2u<<20, TX_FIELDS=16, TX_LIMIT=7,
       TX_ROWS=96, TX_PROGRAM=4u<<20, TX_NODES=256, TX_SIGNATURE=64 };
enum { TX_OK, TX_LEASE, TX_PROOF, TX_RECEIPT, TX_FORMAT, TX_SOURCE, TX_POLICY,
       TX_BUDGET, TX_MAPPING, TX_INTEGRITY, TX_WIRE, TX_REALM, TX_COMMIT, TX_PAINT };
enum { SLOT_INLINE, SLOT_DATA, SLOT_UNIT, SLOT_ASYNC, SLOT_DEFER };
typedef struct { uint64_t expires_us; uint32_t random[4]; } TXLease;
typedef struct { TXLease txn; uint64_t stop_ns; unsigned char owner[32]; } Challenge;
typedef struct {
    uint32_t slot,begin,after,stop,parent,role,src,length;
} Original;
typedef struct {
    uint32_t status,first,slots,assets,states,fields,meta,layers,known,nodes;
    Original map[TX_ROWS];
} Catalog;
typedef struct {
    uint32_t size,slot;
    unsigned char digest[32];
} Part;
typedef struct {
    Challenge challenge;
    uint32_t magic,count,port,total,mode,reserved;
    unsigned char map[32];
    Part part[1+TX_LIMIT];
} Assignment;
typedef struct {
    uint32_t code,first,slots,program,attempts,faults,first_throw,first_turn;
    uint32_t initial,attached,paint,buttons,tap,ack,changed,frames;
} Result;
typedef struct {
    char *url,*body,*fields[1+TX_FIELDS];
    unsigned size,count,port;
} Record;
_Static_assert(sizeof(TXLease)==24&&sizeof(Challenge)==64&&sizeof(Original)==32&&
               sizeof(Catalog)==3112&&sizeof(Assignment)==440&&sizeof(Result)==64,"ABI");
static inline int live_challenge(const Challenge *c){
    uint64_t now=(uint64_t)g_get_monotonic_time()*1000ull;
    return c->txn.expires_us>now/1000&&memcmp(c->owner,(unsigned char[32]){0},32)&&
           c->stop_ns>now&&c->stop_ns-now<=2400000000ull&&c->stop_ns<=c->txn.expires_us*1000ull&&
           c->txn.expires_us-now/1000<=12000000ull&&
           (c->txn.random[0]|c->txn.random[1]|c->txn.random[2]|c->txn.random[3]);
}
/* Only private test-server script paths. This further narrows the ordinary
 * scanner grammar. A syntactically valid path alone grants nothing. */
static inline int test_route(const char *s){
    if(!s||strlen(s)!=28||memcmp(s,"/packs/",7)||s[23]!='-'||
       s[24]<'1'||s[24]>'7'||strcmp(s+25,".js"))return 0;
    return strspn(s+7,"0123456789abcdef")==16;
}
void release(Record *);
int decode(const unsigned char *,unsigned,const TXLease *,int,Record *);
int digest_equal(const void *,size_t,const unsigned char *);
void grant_token(TXLease *,const TXLease *,const unsigned char *,unsigned,const char *);
#endif
