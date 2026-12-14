#ifndef LILT_TEST_SCREEN_WIRE_H
#define LILT_TEST_SCREEN_WIRE_H
#include <stdint.h>
/* Private native-endian, local pipes only. The display and the producer
 * never share a handle. A fresh identity, document, generation and
 * consecutive frame numbers are mandatory on every pipe. */
enum {
    SCR_VERSION=0x10002, SW=800, SH=600, SS=3*SW, SN=SS*SH, MAX_FRAMES=10,
    INIT=1, MAPPED, FRAME, PAINTED, PROMPT, ARMED, ACTION, END, TIMING,
    FETCH, RESPONSE, DONE, INPUT_KEY=20, NEXT_DOC,
    TAP=1, HIDE, SHOW
};
typedef struct {
    uint64_t key,doc;
    uint32_t version,kind,generation,seq,a,b,c,d;
} Record;
_Static_assert(sizeof(Record)==48,"screen header");
static inline Record rec(Record id,unsigned kind,unsigned seq,unsigned a,unsigned b,unsigned c,unsigned d){
    return (Record){id.key,id.doc,SCR_VERSION,kind,id.generation,seq,a,b,c,d};
}
static inline int match(Record m,Record id,unsigned kind,unsigned seq){
    return id.key && id.doc && id.generation && m.key==id.key && m.doc==id.doc &&
           m.generation==id.generation && m.version==SCR_VERSION && m.kind==kind && m.seq==seq;
}
static inline int empty(Record m){return !(m.a||m.b||m.c||m.d);}
static inline int geometry(Record m){return m.a==SW && m.b==SH && m.c==SS && m.d==SN;}
static inline int edit_key(Record m,Record id,unsigned seq){
    return match(m,id,ACTION,seq)&&m.a==INPUT_KEY&&!m.c&&!m.d&&
        (m.b==8||m.b==13||(m.b>='a'&&m.b<='z'));
}
static inline int valid_input(Record m,Record id,unsigned n,int hidden){
    if(!match(m,id,ACTION,n)||m.d)return 0;
    if(m.a==TAP)return !hidden && m.b<SW && m.c<SH;
    return !m.b&&!m.c&&m.a==(hidden?SHOW:HIDE);
}
#endif
