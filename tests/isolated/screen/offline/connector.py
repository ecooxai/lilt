#!/usr/bin/python3
"""Invoke the actual acquire/source/assembly/display chain with a synthetic
pipe executable only. Never contact a host or launch the HTTPS loader.
"""
from pathlib import Path
from time import monotonic
from unittest.mock import patch
import json,sys,subprocess
import bound as view
from display import host,require,run_private
from box import iso
import bundle,acquire,assembly as a

FIXTURE=Path('build/isolated/screen/lilt-fixture-loader').resolve()
OUT=Path('tmp/connector97').resolve()
def main():
    began=host.now()
    original=(acquire.LOADER,bundle.LOADER)
    require(original[0]==original[1] and FIXTURE not in original,'fixture identity')
    launches=[]
    def check(event,args):
        if event=='subprocess.Popen':
            path=Path(args[0]).resolve()
            require(path not in original and path.name!='loader','real loader prohibited')
            if path==FIXTURE:launches.append(args[1][1])
        if event in ('socket.connect','socket.getaddrinfo'):raise RuntimeError('network prohibited')
    sys.addaudithook(check)
    require(FIXTURE.name=='lilt-fixture-loader','fixture missing')
    pin=iso.executable_id(FIXTURE)
    syms=subprocess.run(['/usr/bin/nm','-P',str(FIXTURE)],check=True,capture_output=True,
                        text=True,env={'PATH':'/usr/bin:/bin'},timeout=3).stdout.splitlines()
    names={l.split()[0].split('@')[0] for l in syms}
    require({'read','write'}<=names and not names&{'socket','connect','getaddrinfo','sendto','recvfrom',
            'open','openat','fopen','execve','dlopen','system'},'unexpected fixture import')
    pins=view.setup(OUT)
    actual_take=iso.take
    received=[]
    def take(proc,size,due):
        result=actual_take(proc,size,due)
        if proc.args[0]==str(FIXTURE):
            require(type(result)==bytearray and len(result)>40,'unexpected wire type')
            received.append(result)
        return result
    def guard():
        require(iso.executable_id(FIXTURE)==pin and acquire.LOADER==bundle.LOADER==FIXTURE,
                'unexpected producer')
    due=monotonic()+22
    negative=[]
    # Only substitute the fixed fixture executable. The reader shim records
    # each true pipe result and returns the exact same object to the producer.
    with patch.object(acquire,'LOADER',FIXTURE),patch.object(bundle,'LOADER',FIXTURE),patch.object(iso,'take',take):
        guard()
        raw,meta=acquire.acquire('watch')
        require(len(received)==1 and received[0] is raw and meta['http']==200 and
                meta['layers']==3 and meta['redirect_count']==0,'first record')
        doc=bytes(raw);del raw
        req=a.discover(doc,due)
        require(req.seen==7 and req.denied==1 and len(req.grants)==6,'discovery')
        entries=[];left=a.MAX-(len(doc)-16)
        for i in range(len(req.grants)):
            guard()
            item=a.authorize(req,i,left)
            body=bundle.source(doc,item,left,due)
            guard()
            require(len(received)==i+2 and type(body)==bytes and body==received[-1][16:],
                    'producer must freeze exactly one complete asset')
            a.approve(req,i,body,left)
            # The previous producer used this mutable slice. Test that
            # neither it nor a mutable view is accepted by the consumer.
            for mutable in (received[-1][16:],memoryview(received[-1])[16:]):
                try:a.approve(req,i,mutable,left)
                except RuntimeError:negative.append([i,type(mutable).__name__])
                else:raise RuntimeError('mutable entry admitted')
            # A later change to the pipe buffer cannot alter frozen bytes.
            frozen=bytes(received[-1][16:])
            received[-1][-1]^=1
            require(body==frozen and body!=received[-1][16:],'shared mutable state')
            entries.append(body)
            left-=len(body)
        require(len(entries[3])>131072 and len(negative)==12,'chunked transfer and denials')
        packet=a.bind(req,tuple(entries))
        guard()
        require(len(packet)==a.MAX-left+16+a.SEAL,'envelope length')
    require(original==(acquire.LOADER,bundle.LOADER) and iso.take is actual_take and
            launches==['watch']+['asset']*6,'unexpected process launch')
    require(view.setup(OUT)==pins and monotonic()<due,'handoff')
    row=view.observe('chain',packet)
    require(row.get('pixel_change') and row['decision']==[0,8,0,0] and
            row['selection']==(9,8,0,1) and row['changed']>0 and row['errors']==0,'expected program output')
    for i,frame in enumerate(row['frames']):
        with view.v.Image.open(OUT/frame['file']) as img:
            view.v.check_points(img.convert('RGB'),[(3,6),(560,8),(777,2)],
                ['#21634e','#21634e','#f9f6ed'] if i else ['#34445b','#f9f6ed','#f9f6ed'],frame)
    require(view.setup(OUT)==pins and not view.v.alive(),'postcondition')
    report=dict(start=began,end=host.now(),fixture=pin,pins=pins,scanner=req.scanner,launches=launches,
                mutable_denials=negative,sizes=[len(x) for x in entries],page=meta,observation=row,
                scope='Private fixture executable only. Real producer, parser, bindings, guest and viewer; no TLS or actual network.')
    (OUT/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS 1 + 6 framed subprocess responses, 6 independent bytes snapshots, 12 mutable denials, '
          '8 attempts, 1 withheld, 2 exact native RGB readbacks; offline only')
if __name__=='__main__':run_private(__file__,main)
