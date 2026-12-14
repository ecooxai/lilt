#!/usr/bin/python3
"""A genuine deferred last request: before the second sample, two GETs do
not exist, and the decoder only has a sealed-identity prefix, not the file.
Only the current native window can cancel or re-key the next generation.
"""
from playback import (MovieSite,DECODE,Path,film,H,W,PIECES,STEPS,WIDTHS,SLOT,
    OPEN,SAMPLE,FINISHED,requests,connect,accept,done)
from https import (endpoints,broker,CLEAN,GUEST,BRIDGE)
from display import (UI,CMD,GEOMETRY,VERSION,MAX,FRAME,FETCH,RESPONSE,PAINTED,
    TAP,STOP,RELOAD,host,surface,child,exit_ok,gone,put,get,sha,iso,require,now,run_private)
import time,json,struct,select,threading

DECODER=DECODE.with_name('lilt-progress')
CLOCK=DECODE.with_name('lilt-screen-clock')
OUT=Path('tmp/live87-window').resolve()
FULL,STATS=17,18
CUT=4
LENGTH=film.STREAM_BYTES
PREFIX=LENGTH*CUT//PIECES

def proof(s):
    return dict(xid=hex(s.xid),mapped=True,frames=s.frames,inputs=s.inputs,presented=len(s.frames))

def step(s,g,b,site,peer,i,which):
    stage=0 if i<CUT else 2
    q=get(g,CMD.size,s.due)
    require(q==s.rec(FETCH,stage,SLOT,i+1,stage),('order',i,CMD.unpack(q)[3:]))
    put(b,q,s.due)
    if i==CUT and which=='cancel':return False
    wanted=film.part(peer.blob,i)
    if i==CUT and which in ('rotate','changed','no-cors','truncated'):wanted=b''
    head=get(b,CMD.size,s.due)
    require(head==s.rec(RESPONSE,stage,SLOT,i+1,200 if wanted else 0,len(wanted)),
            ('reply',i,CMD.unpack(head)[3:]))
    data=get(b,len(wanted),s.due) if wanted else b''
    require(data==wanted,'unbound bytes')
    requests(site,peer,i+1)
    if i==CUT and which=='stale-response':
        old=list(CMD.unpack(head));old[4]^=1
        put(g,CMD.pack(*old),s.due)
        return False
    put(g,head+data,s.due)
    return bool(wanted)

def stop(s,b,g,clock,site,peer,which,record):
    if which=='cancel':
        require(peer.waiting.wait(.4),'fifth GET never reached TLS peer')
        require(not peer.completed.is_set(),'response already sent')
    requests(site,peer,CUT if which in ('escape','no-gesture','wrong-receipt') else CUT+1)
    if which in ('cancel','escape'):
        key=RELOAD if which=='cancel' else STOP
        start=time.monotonic()
        s.input(key)
        record['event_ms']=round((time.monotonic()-start)*1000,2)
    start=time.monotonic()
    b.stdin.close();g.stdin.close();clock.stdin.close()
    exit_ok(clock,6,s.due)
    exit_ok(g,6,s.due)
    exit_ok(b,9 if which=='cancel' else 6 if which in
            ('escape','no-gesture','wrong-receipt','stale-response') else 0,s.due)
    ms=round((time.monotonic()-start)*1000,2)
    require(ms<500,'slow cancellation')
    if which=='cancel':
        require(not peer.completed.is_set(),'cancel waited for server')
        peer.release.set()
        require(peer.completed.wait(.5),'missing released response')
    record.update(cancel_ms=ms,reaped=True,closed_before_reply=which=='cancel')

def tail(s,site,peer,b,g,clock,event,ack,image,which,record):
    require(len(s.frames)==2 and s.frames[1]['pts_us']==0,'no pre-EOF readback')
    requests(site,peer,CUT)
    if which in ('no-gesture','wrong-receipt'):
        # A valid renderer request may exist but is not itself authority.
        # Consume its entire record, then deliberately withhold it.
        require(get(g,CMD.size,s.due)==s.rec(FETCH,2,SLOT,CUT+1,2),'missing pending request')
        if which=='no-gesture':
            put(b,s.rec(PAINTED,1,*GEOMETRY),s.due)
        else:
            put(b,event+s.rec(PAINTED,0,*GEOMETRY),s.due)
        stop(s,b,g,clock,site,peer,which,record)
        return False
    put(b,event+ack,s.due)
    for i in range(CUT,PIECES):
        if not step(s,g,b,site,peer,i,which):
            if which in ('rotate','changed','no-cors','truncated'):
                accept(s,g,'blocked',0,image)
            stop(s,b,g,clock,site,peer,which,record)
            return False
    exit_ok(b,0,s.due)
    response=get(g,CMD.size,s.due)
    require(response==s.rec(FULL,2,LENGTH,PREFIX,PIECES,0),'missing final MSE seal')
    all_bytes=get(g,LENGTH,s.due)
    require(all_bytes==peer.blob and sha(all_bytes)==film.STREAM_HASH,'final mismatch')
    record['sealed_at']=now()
    put(clock,response+all_bytes,s.due)
    return True

def present(s,site,peer,b,g,clock,which,record,timestamps):
    capture=which=='reload'
    require(not select.select([g.stdout,b.stdout],[],[],.015)[0],'autoplay or premature response')
    requests(site,peer,CUT)
    event=s.input(TAP,400,276)
    start=time.monotonic()
    put(g,event,s.due)
    h=get(g,CMD.size,s.due)
    require(h==s.rec(OPEN,1,PREFIX,W,H,24),('native play',CMD.unpack(h)[3:]))
    cut=get(g,PREFIX,s.due)
    require(cut==peer.blob[:PREFIX],'prefix differs')
    requests(site,peer,CUT)
    record.update(bytes_before_play=PREFIX,prefix=sha(cut))
    put(clock,h+cut,s.due)
    first=None
    for n,i in enumerate(STEPS):
        stamp=timestamps[i]
        h=get(clock,CMD.size,s.due)
        require(h==s.rec(SAMPLE,n+1,i,stamp,W,H),('pts',i,CMD.unpack(h)[3:]))
        frame=get(clock,W*H*3,s.due)
        if n<2:requests(site,peer,CUT)
        put(g,h+frame,s.due)
        if n==1 and not tail(s,site,peer,b,g,clock,event,first,frame,which,record):return
        painted=accept(s,g,'playing',WIDTHS[n],frame,'stream-'+str(i) if capture else None)
        delta=round((time.monotonic()-start)*1e6)
        require(stamp-3000<=delta<=stamp+900000,'movie not clocked')
        s.frames[-1].update(pts_us=stamp,index=i,elapsed_us=delta,before_seal=n==0)
        if n==0:
            first=painted
            requests(site,peer,CUT)
            require(not peer.waiting.is_set(),'fifth request before first paint')
            record.update(first_acked=now(),parts_at_first_readback=4)
            if which=='escape':
                stop(s,b,g,clock,site,peer,which,record)
                return
        put(clock,painted,s.due)
    stats=get(clock,CMD.size,s.due)
    samples,nonzero,count,pcm=CMD.unpack(stats)[6:]
    require(stats==s.rec(STATS,5,samples,nonzero,7,pcm) and 23000<=samples<=26000 and
            12000<=nonzero<=samples and 0<pcm<samples,('decoded counts',samples,nonzero,count,pcm))
    end=get(clock,CMD.size,s.due)
    require(end==s.rec(FINISHED,5,24,1000000,W,H),'EOF')
    exit_ok(clock,0,s.due)
    put(g,end,s.due)
    accept(s,g,'ended',WIDTHS[-1],frame,'stream-end' if capture else None)
    s.frames[-1].update(pts_us=1000000,elapsed_us=round((time.monotonic()-start)*1e6))
    require(len({row['video_rgb'] for row in s.frames[1:-1]})==len(STEPS),'duplicate images')
    require(len(s.inputs)==1 and record['first_acked']<record['sealed_at'],'proof order')
    requests(site,peer,PIECES)
    done(s,g,PIECES)
    record.update(decoded=24,decoded_before_seal=count,pcm_before_seal=pcm,
                  muted_samples_24k=samples,nonzero_samples=nonzero,reaped=True)

def session(s,root,site,peer,which,cmd,images,stamps):
    print('test',which,flush=True)
    site.plan=peer.plan=site,peer,which
    site.records=[];peer.records=[]
    for srv in (site,peer):
        srv.waiting.clear();srv.release.clear();srv.completed.clear()
    record=dict(case=which)
    with broker(root,images[BRIDGE]) as b:
        boot=connect(s,b,site,peer)
        with child(cmd) as g:
            s.due=time.monotonic()+4
            require(struct.unpack('=4I',get(g,16,s.due))==(iso.READY[0],VERSION,MAX,GEOMETRY[-1]),'ready')
            pid=host.worker(g.pid,GUEST)
            host.verify(pid,GUEST,images[GUEST])
            put(g,boot,s.due)
            for i in range(CUT):
                require(step(s,g,b,site,peer,i,which),'early failure')
            accept(s,g,'ready',label='stream-ready' if which=='reload' else None)
            with child([str(CLOCK)]) as clock:
                present(s,site,peer,b,g,clock,which,record,stamps)
            gone(pid)
    record.update(proof(s))
    record.update(requests=[len(site.records),len(peer.records)])
    return record

def main():
    OUT.mkdir(exist_ok=True,parents=True)
    blob=Path('tmp/live87/clock.mp4').read_bytes()
    require(len(blob)==LENGTH and sha(blob)==film.STREAM_HASH,'input pin')
    data=json.loads(Path('tmp/live87-probe.out').read_text())
    stamps=[round(float(f['best_effort_timestamp_time'])*1e6) for f in
            data['frames'] if f['media_type']=='video']
    require(len(stamps)==24 and all(abs(v-i*1e6/24)<=1 for i,v in enumerate(stamps)),'source clock')
    identity=lambda:{path:iso.executable_id(path) for path in (GUEST,BRIDGE,CLEAN,UI,CLOCK,DECODER)}
    images=identity();cmd=host.invocation(GUEST)
    rows=[]
    with endpoints(MovieSite) as (root,a,b):
        for srv in (a,b):
            srv.blob=blob;srv.progressive=True;srv.completed=threading.Event()
        for n,case in enumerate(('play','cancel','rotate','no-cors','changed','truncated',
                                 'escape','no-gesture','wrong-receipt','stale-response')):
            site,peer=(a,b) if n%2==0 else (b,a)
            require(identity()==images,'changed executable')
            with surface(OUT,images[UI]) as s:
                row=session(s,root,site,peer,case,cmd,images,stamps)
                rows.append(row)
                row['direction']='A->B' if site is a else 'B->A'
                if case=='cancel':
                    require(len(s.frames)==2 and row['closed_before_reply'],'late/extra paint')
                    old=s.xid
                    s.reload()
                    require(s.xid==old,'new window')
                    other=session(s,root,site,peer,'reload',cmd,images,stamps)
                    other.update(same_process_window=True,old_surface_blanked=True,direction=row['direction'])
                    rows.append(other)
                s.finish()
            require(identity()==images,'changed executable')
    require([f['rgb'] for f in rows[0]['frames']]==[f['rgb'] for f in rows[2]['frames']],
            'different reload output')
    outcome=dict(utc=now(),cases=rows,images={k.name:v for k,v in images.items()},
       scope='Ephemeral TLS origins, pinned A/V fixture, host-issued gesture, first frame on four chunks before either remaining request. PCM decoded to counts, never a real output. Four 480x270 samples in 800x600 private GTK. Not site playback or continuous fps.')
    (OUT/'report.json').write_text(json.dumps(outcome,indent=2)+'\n')
    print('PASS',len(rows),'sessions',sum(r['presented'] for r in rows),'readbacks,',
          sum(sum(r['requests']) for r in rows),'TLS requests; same-window rekey, all reaped')

if __name__=='__main__':run_private(__file__,main)
