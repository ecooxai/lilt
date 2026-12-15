#ifndef LILT_PRIVATE_PAIR_H
#define LILT_PRIVATE_PAIR_H
/* Local, fixed-size, native-endian messages between two independently
 * confined processes and the same test supervisor. No strings on output. */
#include <stdint.h>
#ifdef LILT_TEST_NETWORK
#error No network API in this image
#endif
enum { HELLO=0x4c504831, ARM=0x4c504131, CASE=0x4c504331,
       PREPARED=0x4c505031, COMPLETE=0x4c505231, VERSION=1,
       MAX_PACKET=32768, MAX_SLOTS=7, BYTES=32 };
enum { EARLY=1, POST_PARSE, ASYNC, STATE_DATA };
#ifdef LILT_PAIR_ADMISSION
#if !defined(LILT_OFFLINE_PAIR) || !defined(LILT_OFFLINE_SURFACE)
#error signed offline validation only
#endif
enum {
    STOP_PACKET=10,STOP_DOCUMENT,STOP_MARKUP,STOP_SPAN,STOP_POLICY,
    STOP_NOMINATION,STOP_ROLE,STOP_MAP,STOP_HEADER,STOP_CONTENT,STOP_PROJECTION
};
extern unsigned stop_stage;
#endif
enum { UNREACHED=0, RETURNED, FAILED, INERT };
enum { NO_ISSUE=0, PROPERTY_READ, OTHER_ISSUE };
typedef struct {uint32_t magic,version,limit,slots;unsigned char challenge[16];} Hello;
typedef struct {
    uint32_t magic,role,example,bytes;
    uint64_t due_ns;
    unsigned char session[16],challenge[16],key[32],signature[64],mac[32];
} Grant;
typedef struct {
    uint32_t magic,role,example,slots,candidate,executable,descriptors,nodes;
    unsigned char common[32],mac[32];
} Prepared;
typedef struct { uint32_t phase,start,end,family; } Turn;
typedef struct {
    uint32_t magic,role,example,slots,attempts,failures,ambiguous,marker;
    Turn turn[MAX_SLOTS];
    unsigned char mac[32];
} Outcome;
_Static_assert(sizeof(Hello)==32&&sizeof(Grant)==184&&sizeof(Prepared)==96&&
               sizeof(Outcome)==176,"pair wire");
#ifdef LILT_OFFLINE_PAIR
int pair_plan(const Grant *,const unsigned char *,Prepared *);
int pair_dispatch(Outcome *);
void pair_teardown(void);
#endif
#endif
