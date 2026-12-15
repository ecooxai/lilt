#!/usr/bin/python3
"""No network. Test the watch *receiver* on invented in-memory responses.
No process in this file invokes the watch collector."""
from pathlib import Path
import hashlib,json,os,struct,sys,tempfile
from datetime import datetime,timezone
from once import one_shot
import host
from host import require,ROOT,WATCH
from verify import document,TYPE

CANDIDATES=('long','one list','nonce','layer','directive','expression','late policy','module','slot cap')
def sample(lease,name):
    body,fields=document(name)
    typed=TYPE.encode()
    size=str(len(body)).encode()
    encoded=[x.encode() for x in fields]
    chunks=WATCH+typed+size+b''.join(encoded)+body
    words=[0x4c464431,len(chunks)+168,11,200,443,len(WATCH),len(typed),len(size),0,len(body),
           len(fields),*map(len,encoded),*([0]*(17-len(encoded)))]
    raw=lease+struct.pack('<28I',*words)+chunks
    return raw+hashlib.sha256(raw).digest()

def main():
    require(len(sys.argv)==1,'no inputs')
    # Test the supervisor's exclusive claim on a disposable fake checkout.
    # The real parent and the network collector are never invoked here.
    start=Path.cwd()
    with tempfile.TemporaryDirectory(dir='tmp') as tmp:
        try:
            os.chdir(tmp)
            Path('.git').mkdir(mode=0o700)
            now=datetime.now(timezone.utc)
            one_shot(now)
            try:one_shot(now)
            except FileExistsError:pass
            else:raise RuntimeError('duplicate attempt')
            claim=Path('.git/lilt-document-claims/watch-fields-20261215')
            require(claim.read_text()==now.isoformat()+'\n' and not claim.stat().st_mode&0o077,'claim')
        finally:os.chdir(start)
    host.select_watch()
    pins,cmd=host.setup()
    bank=json.loads((ROOT/'strict.json').read_bytes())
    require(bank['requests']==32 and bank['receivers_reaped']==13 and
            bank['binaries']=={x.name:host.iso.executable_id(x) for x in
                              (ROOT/'strict-loop',ROOT/'inspect',host.CLEAN)},'need current private result')
    by_case={row['case']:row for row in bank['rows']}
    outcomes=[]
    for name in CANDIDATES:
        due,lease=host.issue()
        packet=sample(lease,name)
        r=host.inspect(packet,443,pins,cmd,due,lease)
        require(dict(case=name,**r)==by_case[name],'inventory changed for '+name)
        outcomes.append(dict(case=name,status=r['status'],first_slot=r['first_slot']))
    require(pins==host.identities(),'identity changed')
    checks=json.loads((ROOT/'report.json').read_bytes())
    require(checks['requests']==28 and checks['receivers_reaped']==13,'private baseline')
    source=sorted(host.HERE.glob('*.py'))
    scripts={x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in source}
    require('once.py' in scripts and 'host.py' in scripts,'driver sources')
    data=dict(scope='Invented receiver-only checks. No real document or collector invocation.',
              binaries=pins,scripts=scripts,results=outcomes,exclusive_claim=True,assets=0,requests=0,attempts=0)
    (ROOT/'synthetic.json').write_text(json.dumps(data,indent=2)+'\n')
    print('PASS',len(outcomes),'synthetic receiver results match loopback, no site request')
if __name__=='__main__':main()
