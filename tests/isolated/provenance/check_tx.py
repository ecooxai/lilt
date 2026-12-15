#!/usr/bin/python3
"""Exercise private TLS, separate original-slot agreement and a single sealed
realm, using independently generated fixtures. Never accepts a host or URL."""
from owner import Issuer,setup,images,require,ROOT,HERE
from pathlib import Path
import tempfile,json,sys
sys.path.insert(0,str(HERE))
from fixtures import generate,site
from verify import TARGET

CASES=('normal','grouped','scaled','no tap','silent','deferred failure',
       'different rule','provider nonce','directive','wrong path','disagree','missing integrity','ungranted','too many slots',
       'wrong mime','redirect','wrong integrity','bad signature','changed plan',
       'swapped','changed commit','cancel','packed overflow')
PRE={'different rule':(6,1),'provider nonce':(6,4),'directive':(6,1),'wrong path':(5,4),
     'missing integrity':(5,4),'too many slots':(7,97)}
REJECT={'wrong integrity':9,'bad signature':2,'changed plan':8,'swapped':3,'changed commit':3}

def attempt(s,tx,case):
    meta=tx.review(disagree=case=='disagree')
    if case in PRE:
        code,first=PRE[case]
        require(meta==dict(stage='preflight refused',code=code,raw=code,first=first),
                (case,'preflight',meta))
        return meta,0
    if case=='ungranted':
        require(meta==dict(stage='not granted',first=4),(case,meta))
        return meta,0
    if case=='disagree':
        require(meta==dict(stage='maps disagree'),(case,meta))
        return meta,0
    slots=49 if case=='scaled' else 46 if case=='packed overflow' else 4
    require(meta['stage']=='admitted' and meta['slots']==slots and
            meta['fields']==(1 if case=='grouped' else 3) and meta['meta']==1 and
            meta['states']==1 and meta['layers']==4 and meta['assets']==len(s.payload[2]),
            (case,'review',meta))
    acquired=tx.assets()
    if case in ('redirect','wrong mime'):
        require(acquired==dict(stage='transport refused',slot=1,
                              code=6 if case=='redirect' else 8),(case,acquired))
        return acquired,1
    if case=='packed overflow':
        require(acquired==dict(stage='budget refused',slot=6) and tx.packed>4<<20,
                (case,acquired))
        return dict(acquired,packed=tx.packed),meta['assets']
    require(acquired['stage']=='complete' and acquired['packed']<=4<<20,
            (case,'accept',acquired))
    result=tx.start(negative=case)
    try:tx.start()
    except RuntimeError:pass
    else:raise RuntimeError('re-used assignment')
    if case=='cancel':
        require(result==dict(stage='cancel'),(case,result))
    elif case in REJECT:
        require(result['stage']=='rejected' and result['code']==REJECT[case] and
                not any(result[k] for k in ('attempts','faults','frames','ack','taps','changed')),
                (case,'must reject before VM',result))
        if case=='wrong integrity':require(result['first']==4,(case,result))
    else:
        require(result['stage']=='evaluated' and result['slots']==slots and not result['first']
                and not result['initial'] and result['packed']==acquired['packed']
                and result['attempts']==slots-1,(case,'launch',result))
        if case=='deferred failure':
            require(result['throw_slot']==1 and result['throw_turn']==3 and result['faults']==1
                and result['frames']==1 and not any(result[k] for k in
                                           ('attached','paint','buttons','taps','ack','changed')),
                (case,'failure attribution',result))
        else:
            tap=int(case!='no tap')
            ack=int(tap and case!='silent')
            require(not result['faults'] and not result['throw_slot'] and not result['throw_turn']
                and result['attached']==result['paint']==result['buttons']==1 and
                result['taps']==tap and result['frames']==1+tap and result['ack']==ack
                and bool(result['changed'])==bool(ack),(case,'surface',result))
    return dict(result,fields=meta['fields'],layers=meta['layers'],assets=meta['assets']),meta['assets']

def check():
    require(len(sys.argv)==1,'local fixture only')
    pins,cmd=setup()
    rows={}
    with tempfile.TemporaryDirectory(dir='tmp') as path:
        work=Path(path).resolve()
        with site(work) as s:
            for case in CASES:
                s.case=case;s.events=[];s.payload=generate(case)
                allowed=tuple(s.payload[2])
                with Issuer(pins,cmd,s.server_port,work,allowed,tap=case!='no tap') as tx:
                    print(case,flush=True)
                    result,n=attempt(s,tx,case)
                    require(s.events==[TARGET,*allowed[:n]] and not s.bad and
                         tx.peers==2+int(result['stage'] in ('evaluated','rejected','cancel'))
                         and images()==pins,(case,'requests/teardown',tx.peers,len(s.events)))
                    rows[case]=dict(result,requests=len(s.events),guests=tx.peers)
                    print(case,result['stage'],flush=True)
    require(images()==pins and rows['normal']['changed']==rows['grouped']['changed'] and
        rows['normal']['packed']==rows['grouped']['packed'],'equivalent CSP')
    totals={k:sum(r.get(k,0) for r in rows.values()) for k in
        ('requests','guests','attempts','faults','taps','ack')}
    report=dict(scope='Only fresh private HTTPS; no page requests, media, display or audience',
                count=len(rows),totals=totals,tests=rows,images=pins)
    (ROOT/'report.json').write_text(json.dumps(report,sort_keys=True,indent=2)+'\n')
    print('private provenance:',len(rows),totals)
if __name__=='__main__':check()
