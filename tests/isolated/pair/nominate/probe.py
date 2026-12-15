#!/usr/bin/python3
"""Finite no-VM preflight; no public URL, script context, signing or general input."""
from pathlib import Path
import ctypes,json,struct,subprocess,sys,time
from examples import CASES,generate,OUT,U,MiB,ordered

sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
import run as pair
from box import verify,worker,require,iso,invocation
ORDERED=sys.argv[1:]==['--ordered']
GUEST=(OUT/('ordered' if ORDERED else 'check')).resolve()
CLEAN=Path('build/isolated/clean').resolve()
STAGES=('ready','lease','document fields or cap','unsupported structure',
        'raw spans and parent map','script policy or role','not one nomination',
        'projection capacity','asset binding','asset fields','asset UTF-8 or SRI',
        'packed program budget','receipt')

def receive(p,due):
    data=iso.take(p,56,due/1e9)
    require(len(data)==56,'result shape')
    words=struct.unpack('<14I',data)
    require(words[0]<len(STAGES) and words[-1]==0,'stage or execution')
    return words

def once(number,name,want,cmd,image,launcher):
    ex=ordered() if ORDERED else generate(name)
    require(iso.executable_id(GUEST)==image and iso.executable_id(CLEAN)==launcher,'binary changed')
    due=time.monotonic_ns()+2_400_000_000
    p=subprocess.Popen(cmd,cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,
                       stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    pids=[]
    try:
        require(iso.take(p,16,due/1e9)==U(0x4f524431 if ORDERED else 0x4e4f4d31,96,4*MiB,56),'profile')
        pid=worker(p.pid,GUEST)
        pids=pair.hierarchy(pid,p.pid)
        verify(pid,GUEST,image)
        pair.same_pipe(pid,p)
        lease=0 if name=='expired' else due
        head_bytes=ex.document if lease and len(ex.document)<=2*MiB else b''
        pair.send(p,struct.pack('<IQ',number,lease)+head_bytes,due)
        head=receive(p,due)
        sent=0
        if not head[0]:
            approved=(0,len(ex.rows),ex.nodes,ex.state_count,len(ex.rows)-ex.state_count-7,6,1,ex.candidate,0,0,0,0,0,0)
            require(head==approved and (not want or want>=8),f'{name} nomination {head}')
            if ORDERED:
                data=iso.take(p,102*4,due/1e9)
                require(len(data)==102*4,'missing slot proof')
                proof=struct.unpack('<102I',data)
                rows=[struct.unpack('<7I',x) for x in ex.rows]
                state=sum(t[3]-t[2] for t in rows if t[6]==1)
                roles=[(ordinal<<8)|(role<<4)|phase for ordinal,_,_,_,_,phase,role in rows]
                require(proof[:6]==(len(rows)-ex.state_count,len(rows),state,ex.arm_a,ex.arm_b,ex.candidate),
                        ('predeclared sizes',proof[:6]))
                require(proof[6:]==tuple(roles+[0]*(96-len(rows))),'original slot identities')
            require(p.poll() is None,'early exit')
            verify(pid,GUEST,image)
            pair.same_pipe(pid,p)
            pair.send(p,U(number+int(name=='stale receipt'))+ex.assets,due)
            sent=len(ex.assets)
            p.stdin.close()
            end=receive(p,due)
            require(end[:1]==(want,) and end[1:8]==head[1:8],f'{name}: results {end}')
            if not want:
                code=len(ex.rows)-ex.state_count
                require(end[8:]==(code-1,code,ex.arm_a,ex.arm_b,1,0),f'{name}: projection {end}')
                if name=='program maximum':require(ex.arm_b==4*MiB,'program extent')
                if name=='document maximum':require(len(ex.document)==2*MiB,'document extent')
            else:require(not end[-2],f'{name}: false match')
        else:
            p.stdin.close()
            end=head
            require(end[0]==want and 0<want<8,f'{name}: preflight {head}, expected {want}')
        require(p.wait(timeout=pair.remainder(due))==0 and p.stdout.read(1)==b'','clean EOF')
        require(pair.reaped(pids,due),'teardown')
        pair.remainder(due)
        rec={'fixture':name,'stage':STAGES[end[0]],'head_bytes_sent':len(head_bytes),'record_bytes_sent':sent}
        if not want:
            rec.update(document_bytes=len(ex.document),visible=end[1],nodes=end[2],
                       state=end[3],inline=end[4],ordinary=end[5],withheld_A=end[6],
                       candidate_ordinal=end[7],executable_A=end[8],executable_B=end[9],
                       packed_A=end[10],packed_B=end[11],normalized_common_match=bool(end[12]),
                       attempts=end[13])
        if ORDERED:
            rec.update(original_fields=3,prior_meta=1,compiled_profiles=proof[0],inert_bytes=proof[2],
                       headers_preserved=True,required_typed_markup=True,permitted_policy_count=1,
                       slot_map=[dict(ordinal=x>>8,role=('inline','state','common','withheld')[x>>4&15],
                                      phase=('sync','async','defer','data')[x&15]) for x in roles])
        return rec
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        if pids:require(pair.reaped(pids,max(due,time.monotonic_ns()+350_000_000)),'residual process')
        p.stdin.close();p.stdout.close()

def main():
    require(len(sys.argv)==1 or ORDERED,'no external inputs')
    require(ctypes.CDLL(None).prctl(36,1,0,0,0)==0,'subreaper')
    cmd=invocation(GUEST)
    image=iso.executable_id(GUEST);launcher=iso.executable_id(CLEAN)
    symbols=subprocess.check_output(['/usr/bin/nm',str(GUEST)],timeout=4)
    require(not any(t in symbols for t in (b' JS_',b' v8_',b'run_realm',b'observe_transcript',
               b'soup_session_',b'g_spawn_',b'gtk_window_',b'avcodec_',b'mse_start')), 'no active backend')
    if ORDERED:
        require(b' tt_compile' in symbols and b' response_policy_fields' in symbols,'missing collectors')
        for line in symbols.splitlines():
            if b'soup_' in line:require(b' soup_message_headers_' in line,'non-header dependency')
    results=[]
    cases={'ordered long document':0} if ORDERED else CASES
    for trial,(name,status) in enumerate(cases.items()):
        result=once(trial,name,status,cmd,image,launcher)
        results.append(result)
        print('ok',name,result['stage'],flush=True)
    require(iso.executable_id(GUEST)==image and iso.executable_id(CLEAN)==launcher,'changed binary')
    totals={'ready':sum(not x for x in cases.values()),'refused_before_intake':sum(0<x<8 for x in cases.values()),
            'refused_after_intake':sum(x>=8 for x in cases.values()),'reaped':len(results)}
    report={'scope':'Authored, finite, no-VM lab. No network transaction, signature, viewer or code execution.',
            'sha256':image,'clean_sha256':launcher,'totals':totals,'cases':results}
    if ORDERED:
        report['scope']='One invented, statically pinned document only. No live service, interpreter or execution.'
    (OUT/('ordered.json' if ORDERED else 'report.json')).write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',totals)
if __name__=='__main__':main()
