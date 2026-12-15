#!/usr/bin/python3
"""No web, image, output script or viewer. The origin label is synthetic."""
from pathlib import Path
import json,sys
import bound as b
from display import host
from box import iso,invocation,probe,require
import flow,assembly as a
from bundle import record

BINARY=Path('build/isolated/lilt-sealed-flow').resolve()
BASE=BINARY.with_name("lilt-sealed-control")
def inspect(packet,pin,cmd,control):
    require(iso.executable_id(BINARY)==pin,'guest identity')
    reply=probe(BINARY,cmd,pin,packet)
    require(iso.executable_id(BINARY)==pin,'unchanged identity')
    code,normal=control
    require(iso.executable_id(BASE)==code,"control identity")
    base=probe(BASE,normal,code,packet)
    require(iso.executable_id(BASE)==code and base[:15]==reply[:15] and
            base[15]==reply[15]&65535 and base[16:]==reply[16:],"different control output")
    require(not any(reply[16:]),'only first diagnostic allowed')
    if reply[0]:
        require(reply[0]==4 and not any(reply[1:]),'noncanonical refusal')
        return None
    rc,n,accepted,missing,denied,faults,phase,called,index,kind,changed,video,links,stop,nodes,trace=reply[:16]
    require(not missing and 0<accepted==called and (phase&7)==7 and not stop and
            0<nodes<=256 and faults<=called and (trace&65535)==index+(kind<<8),'uncommitted reply')
    edge,origin=flow.tag(trace)
    require(bool(edge) or trace<65536,'unknown label')
    return dict(selected=called,candidates=n,denied=denied,errors=faults,first=index,kind=kind,
                operand=flow.READS[edge],origin=flow.DESCRIPTIONS[origin],video=video,changed=changed)
def sample(code):
    # Exact script order; one inert state tag, six parser-inserted
    # classic scripts, the first measured read is in an external body.
    body=b.p.tag('{"state":7}',b.TAG)
    body+=b.p.tag('window.chain=1;')+b.p.tag('window.chain++;')*5
    body+=b.SKIP+b.p.ext(b.ADDR,code)+b.p.tag('window.chain++;')+b.COMMIT
    return b.assemble(body,(record(a.ORIGIN+b.ADDR.encode(),code.encode()),))

def main():
    require(len(sys.argv)==1,'no external inputs')
    def private(event,args):
        if event in ('socket.connect','socket.getaddrinfo'):raise RuntimeError('no network')
        if event=='subprocess.Popen' and Path(args[0]).name not in ('ldd','bwrap'):
            raise RuntimeError('unexpected executable')
    sys.addaudithook(private)
    pin=iso.executable_id(BINARY)
    cmd=invocation(BINARY)
    control=iso.executable_id(BASE),invocation(BASE)
    started=host.now()
    result={}
    def check(name,packet,edge,origin,count=9,denied=1,errors=1,first=7,family=25):
        r=inspect(packet,pin,cmd,control)
        require(r and not r['video'] and
                [r[k] for k in ('selected','denied','errors','first','kind','operand','origin')]==
                [count,denied,errors,first,family,flow.READS[edge],flow.DESCRIPTIONS[origin]],(name,r))
        result[name]=r
    cases={r['name']:r for r in flow.inputs()}
    for name in ('local','formal','captured','named','browser interface','computed','minified catalog with regex',
                 'ordinary object','reversed aliases','live capture','closure after owner exits','double local',
                 'missing parameter','overwritten','opaque getter','return path','not last formal',
                 'global alias','key catalog after regex','coercion with decoy','getter forwarding inner index',
                 'proxy forwarding inner index','index as argument','index via capture','index via return',
                 'unknown global','different case','undefined on window','object key match',
                 'property defined on global','deleted global','inherited object',
                 'function key match','primitive key match','prior global lookup','prior global caught',
                 'no prototype','symbol same description','indexed undefined','inherited undefined',
                 'array out of range','undefined array entry','absent integer property',
                 'typed array out of range','reentrant accessor'):
        row=cases[name]
        check(name,sample(row['before']),row['expected'],row['origin'])
    check('no faults',sample('void 0;'),0,0,errors=0,first=0,family=0)
    check('direct window',sample('window.ExampleAbsent.prototype;'),5,flow.WINDOW)
    check('second failure',b.assemble(b.START+b.p.tag('window.ExampleAbsent.prototype;')+
          b.p.tag('window.HTMLAreaElement.prototype;')),5,flow.WINDOW,count=3,denied=0,errors=2,first=2)
    doc,items=b.dense(True)
    check('full ledger',a.bind(b.discover(doc),items),5,flow.OBJECT,count=47)
    good=sample('void 0;')
    def flip(index):
        other=bytearray(good);other[index]^=1;return bytes(other)
    bad={'header':flip(-a.SEAL),'document':flip(122),'script':flip(-a.SEAL-1),
         'ordinal':flip(-a.SEAL+88),'tag':flip(-a.SEAL+100),'resource':flip(-a.SEAL+132),
         'clock':good[:-8]+bytes(8)}
    for name,packet in bad.items():
        require(inspect(packet,pin,cmd,control) is None,name)
    summary=dict(start=started,end=host.now(),pin=pin,baseline=control[0],samples=result,denials=list(bad),
                 scope='Closed synthetic connector. One bounded numeric hint. No image, network or device channel.')
    Path('tmp/flow-sealed.json').write_text(json.dumps(summary,indent=2)+'\n')
    print('PASS',len(result),'bound synthetic cohorts,',len(bad),'refusals. No display or network.')
if __name__=='__main__':main()
