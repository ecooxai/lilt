/* One UTF-8 byte buffer in. Fixed-size token/span records out. */
#define _GNU_SOURCE
#include "worker_runtime.h"
#include "markup_scan.h"
int main(int argc,char **argv){
    (void)argv;if(argc!=1)return 2;
    const struct rlimit cpu={1,1},memory={48u*1024*1024,48u*1024*1024},core={0,0};
    if(setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&memory)||setrlimit(RLIMIT_CORE,&core))return 9;
    alarm(2);
    if(protect())return 9;
    MarkReady ready={MARKUP_ABI,MARKUP_LIMIT,MARKUP_PARTS,MARKUP_ATTRS};
    MarkRequest q;
    if(transfer(&ready,sizeof ready,1)||transfer(&q,sizeof q,0)||q.abi!=MARKUP_ABI||q.bytes>MARKUP_LIMIT)return 2;
    char *s=calloc((size_t)q.bytes+1,1);if(!s)return 3;
    Markup m={0};
    int ok=!transfer(s,q.bytes,0)&&mark_parse(s,q.bytes,&m)&&
           !transfer(&m.h,sizeof m.h,1)&&!transfer(m.parts,sizeof(MarkPart)*m.h.parts,1)&&
           !transfer(m.fields,sizeof(MarkAttr)*m.h.fields,1);
    free(m.parts);free(m.fields);free(s);
    return ok?0:4;
}
