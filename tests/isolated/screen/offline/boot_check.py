#!/usr/bin/python3
"""Synthetic-only validation of the sealed C boundary observer."""
from pathlib import Path
import sys,time,json
from boot_cases import fixtures,b,a
from display import host
from box import require,iso,probe,invocation
from manifest import plan,SCAN,sha
TRACED=Path('build/isolated/lilt-synthetic-order').resolve()
CONTROL=TRACED.with_name('lilt-sealed-control')

def timing(word):
    if not word:return None
    turn,slot,phase,kind=(word>>s&255 for s in (0,8,16,24))
    return dict(dispatch=turn,catalog_slot=slot,
        boundary=('none','in evaluation','between evaluations or after final','before scripts')[phase],
        type=('initial','inline classic','sync classic','async classic','defer classic')[kind])

def main():
    require(len(sys.argv)==1,'no external inputs')
    def offline(event,args):
        if event in ('socket.connect','socket.getaddrinfo'):raise RuntimeError('no network')
        if event=='subprocess.Popen' and Path(args[0]).name not in ('ldd','bwrap'):
            raise RuntimeError('unexpected executable')
    sys.addaudithook(offline)
    started=host.now()
    paths=TRACED,CONTROL,SCAN,SCAN.parent/'clean'
    def pin():return {x.name:iso.executable_id(x) for x in paths}
    fixed=pin()
    check,ordinary,scan=[invocation(x) for x in paths[:3]]
    rows={};bad=[]
    for case in fixtures():
        require(fixed==pin(),'binary identity')
        grant,limits=plan(case.doc,scan,fixed[SCAN.name])
        require(len(grant)==len(case.entries) and not limits['broker_declines'] and
                limits['first_decline']==case.omission,(case.name,'eligibility',limits['first_decline']))
        request=a.discover(case.doc,time.monotonic()+20)
        packet=a.bind(request,case.entries)
        require(sha(packet[:-a.SEAL])==case.digest() and fixed==pin(),'sealed payload')
        raw=probe(TRACED,check,fixed[TRACED.name],packet)
        ref=probe(CONTROL,ordinary,fixed[CONTROL.name],packet)
        require(raw[:16]==ref[:16] and not any(ref[16:]),(case.name,'different behavior',raw[:16],ref[:16]))
        require(fixed==pin(),'binary identity')
        fault=int(bool(case.issue))
        rc,n,allowed,lost,denied,errors,phase,count,first,kind,changes,video,links,stop,nodes=raw[:15]
        require(not rc and not lost and not stop and allowed==count and
                phase&7==7 and not video and n==count+denied,(case.name,'incomplete path'))
        if (denied,errors,first,kind,raw[16:])!=(case.withheld,fault,case.issue,25*fault,case.expected):
            bad.append((case.name,(denied,errors,first,kind),raw[16:],case.expected))
        if not case.issue:require(changes>0,(case.name,'missing positive marker'))
        detail=dict(profile=case.category,admitted=count,denied=denied,first=first,
                    refusal=limits['first_decline'],errors=errors,changed=changes)
        for field,number in zip(('consumer','earlier','removed','first_after','lexical'),raw[16:21]):
            detail[field]=timing(number)
        rows[case.name]=detail
    # Even a correctly associated, policy-eligible transcript not in the
    # precompiled set must not reach execution.
    outside=b.assemble(b.START+b.p.tag('document.title="not pinned";'))
    good=fixtures()[0]
    packet=a.bind(b.discover(good.doc),good.entries)
    for name,payload in [('not pinned',outside),('clock absent',packet[:-8]+bytes(8)),
                         ('association',packet[:-a.SEAL]+bytes(a.SEAL))]:
        denial=probe(TRACED,check,fixed[TRACED.name],payload)
        require(denial==(4,)+(0,)*22,(name,'expected full refusal'))
    for item in bad:print('Mismatch',*item,flush=True)
    require(fixed==pin() and not bad,'labels did not reproduce')
    report=dict(scope='Only pinned artificial fixtures. Never a site replay, provider identity, or proof of a usable value. No network or display. Catalog slot counts admitted programs and inert states only. A post-evaluation interval can contain several events.',
        start=started,end=host.now(),pins=fixed,paired=len(rows),rejections=3,observations=rows)
    Path('tmp/order-controls.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',len(rows),'synthetic paired snapshots; 3 additional denials. No external data.')
if __name__=='__main__':main()
