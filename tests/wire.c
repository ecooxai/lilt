/* Synthetic in-memory protocol contracts for the isolated interpreter. */
#include "src/script_wire.h"
#include <assert.h>
#include <stdio.h>

int main(void){
    ScriptReady ready=ready_for(0);
    assert(ready_match(&ready,0)&&!ready_match(&ready,1));
    ready.abi--;assert(!ready_match(&ready,0));ready.abi++;
    ready.mode|=SCRIPT_FIXTURE;assert(!ready_match(&ready,0));
    ready=ready_for(1);ready.capacity++;assert(!ready_match(&ready,1));
    static ScriptPage p;
    p.document_id=73;
    p.abi=SCRIPT_ABI;
    p.count=5;
    p.scripts=1;
    p.offsets[1]=64;
    assert(wire_seal(&p,FRAME_DOCUMENT,0));
    const size_t upload=p.frame_bytes;
    assert(upload==SCRIPT_HEADER+5*sizeof(JNode)+64+sizeof(ProgramInfo));
    assert(!wire_identify(&p,FRAME_INITIAL,73,0));
    assert(wire_seal(&p,FRAME_INITIAL,0));
    const size_t reply=p.frame_bytes;
    assert(reply==SCRIPT_HEADER+5*sizeof(JNode));
    assert(!wire_identify(&p,FRAME_INITIAL,74,0));
    assert(!wire_identify(&p,FRAME_INITIAL,73,1));
    assert(!wire_seal(&p,FRAME_ACTION,0));
    assert(wire_seal(&p,FRAME_ACTION,1));
    assert(!wire_identify(&p,FRAME_ACTION,73,2));
    p.frame_bytes--;
    assert(!wire_identify(&p,FRAME_ACTION,73,1));
    p.frame_bytes++;
    assert(wire_identify(&p,FRAME_ACTION,73,1));
    assert(!wire_seal(&p,FRAME_ACTION,SCRIPT_ACTIONS+1));
    ProgramInfo info={.kind=CLASSIC_SYNC,.parent=3,.order=7};
    assert(program_valid(&info,5,6)&&!program_valid(&info,3,6)&&!program_valid(&info,5,7));
    info.source[sizeof info.source-1]='q';assert(!program_valid(&info,5,6));
    p.count=WIRE_NODES+1;
    assert(!wire_seal(&p,FRAME_DOCUMENT,0));
    p.count=WIRE_NODES;p.scripts=SCRIPT_LIMIT;
    for(uint32_t i=1;i<=p.scripts;i++)p.offsets[i]=i;
    p.offsets[SCRIPT_LIMIT]=PROGRAM;
    assert(wire_seal(&p,FRAME_DOCUMENT,0));
    assert(p.frame_bytes==SCRIPT_HEADER+WIRE_NODES*sizeof(JNode)+PROGRAM+SCRIPT_LIMIT*sizeof(ProgramInfo));
    assert(sizeof p < 2u*1024*1024);
    assert(wire_seal(&p,FRAME_INITIAL,0)&&p.frame_bytes<=sizeof p);
    p.offsets[SCRIPT_LIMIT]=PROGRAM+1;
    assert(!wire_seal(&p,FRAME_DOCUMENT,0));
    p.offsets[SCRIPT_LIMIT]=0;
    assert(!wire_seal(&p,FRAME_DOCUMENT,0));
    p.scripts=SCRIPT_LIMIT+1;
    assert(!wire_seal(&p,FRAME_DOCUMENT,0));
    printf("Interpreter frames: sequence, identity and length OK; five nodes + 64 source bytes: %zu sent, %zu received, capacity %zu\n",upload,reply,sizeof p);
    return 0;
}
