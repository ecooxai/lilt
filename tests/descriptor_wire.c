/* Private fixture protocol only. No worker is started by these checks. */
#include "src/script_wire.h"
#include <stdio.h>
#ifndef LILT_TEST_NETWORK
#error private trial protocol required
#endif
static unsigned count;
#define REQUIRE(x) do{ if(!(x)){fprintf(stderr,"descriptor check failed at %d\n",__LINE__);return 1;}count++; }while(0)

int main(void){
    ScriptReady r=ready_for(0);
    REQUIRE(ready_match(&r,0));
    r.mode=SCRIPT_FIXTURE;
    REQUIRE(!ready_match(&r,0));
    static ScriptPage p;
    p.document_id=150;
    p.abi=SCRIPT_ABI;
    p.viewport=(MediaViewport){800,600,1000,1};
    p.scripts=4;
    p.offsets[1]=0;p.offsets[2]=0;p.offsets[3]=3;p.offsets[4]=3;
    p.descriptor[0]=p.descriptor[1]=p.descriptor[3]=1;
    REQUIRE(wire_seal(&p,FRAME_DOCUMENT,0));
    REQUIRE(p.frame_bytes==SCRIPT_HEADER+4*sizeof(ProgramInfo)+3);
    REQUIRE(wire_seal(&p,FRAME_INITIAL,0)&&p.frame_bytes==SCRIPT_HEADER);
    REQUIRE(wire_seal(&p,FRAME_ACTION,1));
    p.descriptor[4]=1;
    REQUIRE(!wire_size(&p,FRAME_DOCUMENT));
    p.descriptor[4]=0;p.descriptor[0]=0;
    REQUIRE(!wire_size(&p,FRAME_DOCUMENT));
    p.descriptor[0]=1;p.descriptor[2]=1;
    REQUIRE(!wire_size(&p,FRAME_DOCUMENT));
    p.offsets[3]=p.offsets[4]=0;
    REQUIRE(!wire_size(&p,FRAME_DOCUMENT));
    p.descriptor[2]=0;p.offsets[3]=p.offsets[4]=PROGRAM;
    REQUIRE(wire_seal(&p,FRAME_DOCUMENT,0));
    p.offsets[3]++;p.offsets[4]++;
    REQUIRE(!wire_size(&p,FRAME_DOCUMENT));
    p.offsets[3]=1;p.offsets[4]=0;
    REQUIRE(!wire_size(&p,FRAME_DOCUMENT));
    p.scripts=SCRIPT_LIMIT;
    memset(p.descriptor,1,sizeof p.descriptor);
    p.descriptor[SCRIPT_LIMIT-1]=0;
    memset(p.offsets,0,sizeof p.offsets);p.offsets[SCRIPT_LIMIT]=1;
    REQUIRE(wire_seal(&p,FRAME_DOCUMENT,0));
    p.scripts++;
    REQUIRE(!wire_size(&p,FRAME_DOCUMENT));
    ProgramInfo s={.order=4,.parent=0,.kind=SCRIPT_DESCRIPTOR,.bits=PS_SRC,
                   .source="/example"};
    REQUIRE(program_valid(&s,1,3));
    REQUIRE(!program_valid(&s,1,4));
    REQUIRE(!program_valid(&s,0,3));
    s.url[0]='/';
    REQUIRE(!program_valid(&s,1,3));
    s.url[0]=0;s.bits=0;
    REQUIRE(!program_valid(&s,1,3));
    s.source[0]=0;
    REQUIRE(program_valid(&s,1,3));
    s.kind=SCRIPT_INERT+1;
    REQUIRE(!program_valid(&s,1,3));
    s.kind=SCRIPT_INERT;
    REQUIRE(!program_valid(&s,1,3));
    s.bits=PS_NOMODULE;
    REQUIRE(program_valid(&s,1,3));
    s.bits|=PS_SRC;
    REQUIRE(!program_valid(&s,1,3));
    printf("%u private descriptor framing checks; no I/O authority\n",count);
    return 0;
}
