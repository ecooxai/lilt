"""A short synthetic decoder-to-window check and independent transport controls."""
from display import (Path,json,sys,time,Surface,CMD,GEOMETRY,UI,INIT,FRAME,PAINTED,PROMPT,
                     TAP,HIDE,SHOW,TIMING,END,put,get,child,exit_ok,sha,require,surface,
                     iso,now,run_private)
SRC=Path('tmp/clip84/fixture.mp4')
CLIP=Path('build/lilt-screen-clip').resolve()
DECODER=Path('build/lilt-media').resolve()
PROOF=Path('tmp/clip84-frames').resolve()
EXPECTED='a13714f015e6f73e474e5ee778d426a2a8cd4640d5c4adc8856ddacf2fe93139'

def playback(digest):
    blob=SRC.read_bytes()
    require(sha(blob)==EXPECTED and len(blob)==130714,'fixture digest')
    frames=json.loads(Path('tmp/clip84-probe.out').read_text())['frames']
    stamps=[round(float(row['best_effort_timestamp_time'])*1e6) for row in frames]
    require(len(stamps)==15 and all(abs(v-i*1e6/24)<=1 for i,v in enumerate(stamps)),'source clock')
    with surface(PROOF,digest) as s,child([str(CLIP)]) as producer:
        due=s.due
        put(producer,s.rec(INIT,0,*GEOMETRY)+blob,due)
        start=None
        for n,i in enumerate((0,6,12)):
            pts=stamps[i]
            require(get(producer,CMD.size,due)==s.rec(TIMING,n,i,pts,15,24),'decoded clock')
            header=get(producer,CMD.size,due)
            pixels=get(producer,GEOMETRY[-1],due)
            ack=s.present(header,pixels,'clip-'+str(i))
            delta=round((time.monotonic()-start)*1e6) if n else 0
            if n:require(pts-3000<=delta<=pts+800000,'presentation time')
            s.frames[-1].update(index=i,pts_us=pts,wall_since_tap_us=delta)
            put(producer,ack,due)
            if not n:
                event=s.input(TAP,380,185)
                start=time.monotonic()
                put(producer,event,due)
        require(len({row['rgb'] for row in s.frames})==3,'frozen output')
        require(get(producer,CMD.size,due)==s.rec(END,3),'EOF')
        exit_ok(producer,0,due)
        return s.finish()

def independent(digest):
    # Neither a color nor a hash is special to the viewer: two independent
    # offline producers can drive the same request/acknowledgment protocol.
    with surface(PROOF,digest) as s:
        for n,(rgb,action) in enumerate(((b'\x28\x32\x37',(TAP,76,53)),
                                        (b'\x17\xab\x84',(TAP,679,544)),
                                        (b'\x4a\x62\xad',(HIDE,)),
                                        (b'\x00\x00\x00',(SHOW,)),
                                        (b'\x4a\x62\xad',None))):
            s.present(s.rec(FRAME,n,*GEOMETRY),rgb*480000)
            if action:s.input(*action,check_hidden=action[0]==SHOW)
        return s.finish()

def refused(digest):
    checked=[]
    for label,pos in (('session',0),('document',1),('generation',4),('order',5),
                      ('width',6),('height',7),('stride',8),('length',9),('early-input',-1)):
        with surface(PROOF,digest) as s:
            msg=list(CMD.unpack(s.rec(FRAME,0,*GEOMETRY)))
            if pos>=0:msg[pos]^=1
            put(s.p,CMD.pack(*msg) if pos>=0 else s.rec(PROMPT,0),s.due)
            s.finish(6)
            checked.append(label)
    return checked

def main():
    PROOF.mkdir(parents=True,exist_ok=True)
    identity=lambda:{key:iso.executable_id(key) for key in (UI,CLIP,DECODER)}
    ids=identity()
    clip=playback(ids[UI])
    controls=independent(ids[UI])
    denied=refused(ids[UI])
    require(identity()==ids,'image changed')
    result=dict(utc=now(),source=EXPECTED,clip=clip,controls=controls,rejected=denied,
                binaries={key.name:v for key,v in ids.items()},
                scope='Offline testsrc2 H.264 clip. Lilt isolated decoder; 15 decoded, 3 sampled for real GTK display. No audio, page script, live site, network, or physical device.')
    (PROOF/'report.json').write_text(json.dumps(result,indent=2)+'\n')
    print('PASS 3 distinct 800x600 native clip captures 0/250/500 ms; in-window clicks, hide/inert tap/resume,',len(denied),'denials, all reaped')

if __name__=='__main__':run_private(__file__,main)
