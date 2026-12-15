"""Frozen two-pass script delivery for the isolated headless test, not a profile.
The broker never receives renderer output, and the renderer has no transport.
All credentials, source, policy values, paths and response hashes stay transient."""
from pathlib import Path
from datetime import datetime,timezone,timedelta
import base64,hashlib,json,struct,subprocess,sys,time
from box import probe,require,iso,invocation
from acquire import acquire
from manifest import ROOT,SCAN,ORIGIN,check,plan,validate,example,SCRIPT
from probe import checks,START

BINARY=(ROOT/'lilt-bundle').resolve()
LOADER=(ROOT/'loader').resolve()
CLEAN=(ROOT/'clean').resolve()
MAX=12*1024*1024
ASSET=8*1024*1024
def pin(binary=BINARY):
    return {p.name:iso.executable_id(p) for p in (binary,SCAN,LOADER,CLEAN)}
def final(doc,assets):
    require(len(assets)<=7)
    combined=bytearray(doc)
    for datum in assets:
        require(len(combined)-16+len(datum)<=MAX)
        combined+=datum
    struct.pack_into('=III',combined,4,5,len(combined)-16,len(assets)+1)
    return combined

def source(doc,authorization,left,due):
    scope=validate(doc,authorization)
    require(1024<=left<=MAX and time.monotonic()<due)
    cap=min(ASSET,left)
    cmd=[str(LOADER),'asset',str(cap)]
    proc=subprocess.Popen(cmd,cwd='/',env={'GIO_USE_VFS':'local','GSETTINGS_BACKEND':'memory'},
        stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0,close_fds=True)
    try:
        require(proc.stdin.write(scope)==len(scope),'path pipe')
        proc.stdin.close()
        reply=iso.take(proc,16+cap+1,due)
        rc=proc.wait(timeout=max(.05,due-time.monotonic()))
        require(rc==0,('static transport refused',authorization.ordinal,rc))
        require(40<len(reply)<=cap+16)
        m,v,n,count,status,hops,ul,ml,cl,bl=struct.unpack('=10I',reply[:40])
        require((m,v,n,count,status,hops)==(0x4f424931,2,len(reply)-16,1,200,0))
        require(0<ul<=512 and ml<128 and cl<=16384 and bl>0 and 40+ul+ml+cl+bl==len(reply))
        require(reply[40:40+ul]==ORIGIN+scope,'authority mismatch')
        require(reply[40+ul:40+ul+ml].lower() in (b'text/javascript',b'application/javascript'))
        # take() collects a mutable pipe buffer. Freeze the accepted record
        # before returning it to a digest-bound assembler or any caller.
        return bytes(memoryview(reply)[16:])
    finally:
        if proc.poll() is None:proc.kill()
        proc.wait(timeout=1)
        proc.stdin.close();proc.stdout.close()
def record(url,body,mime=b'text/javascript',hop=0):
    return struct.pack('=6I',200,hop,len(url),len(mime),0,len(body))+url+mime+body

def explain(diagnostic):
    import re
    words=['n/a']+re.findall(r'"([A-Za-z_0-9]+)"',Path(__file__).with_name('apis.inc').read_text())
    require(len(words)<=241)
    items=[]
    for field in diagnostic:
        if not field:continue
        step,why,api,frame=(field>>s & 255 for s in (0,8,16,24))
        require(api<len(words))
        items.append([step,why,words[api],('no frame','inline','external','label only')[frame]])
    return items

def tests(cmd,scmd,fixed,binary=BINARY):
    check(scmd,fixed[SCAN.name])
    raw=checks(binary,cmd,fixed[binary.name],version=5)
    script=b"document.getElementById('marker').textContent='Ready';document.title='Rendered';"
    sri=b'sha256-'+base64.b64encode(hashlib.sha256(script).digest())
    main=SCRIPT.replace(b'defer',b'integrity="'+sri+b'"')
    doc=example(main)
    entries,_=plan(doc,scmd,fixed[SCAN.name])
    require(len(entries)==1)
    expected=ORIGIN+validate(doc,entries[0])
    good=record(expected,script)
    cases={}
    def case(name,doc,items,works,entry_denied=False):
        out=probe(binary,cmd,fixed[binary.name],final(doc,items))
        if entry_denied:
            require(out[:8]==(3,0,0,0,0,0,9,0) and not any(out[8:]),(name,out))
        elif works:
            require(out[:7]==(0,1,1,0,0,0,31) and out[7]==1,(name,out))
        else:
            require(out[0]!=0 and not out[7] and not out[6],(name,out))
        cases[name]=list(out)
    case('ordered',doc,[good],True)
    case('invalid SRI',doc,[record(expected,script+b' ')],False)
    case('wrong address',doc,[record(expected+b'.js',script)],False)
    case('wrong origin',doc,[record(b'https://other.invalid/script.js',script)],False)
    case('redirected',doc,[record(expected,script,hop=1)],False)
    case('wrong MIME',doc,[record(expected,script,b'text/html')],False)
    case('extra body',doc,[good,good],False)
    case('changed policy',doc.replace(b"'self'",b"'none'"),[good],False)
    case('changed script reference',doc.replace(b'one.js',b'two.js'),[good],False)
    case('default source refuses',example(main,"script-src 'nonce-Qmx1ZQ==', default-src 'none'"),[good],False)
    case('strict cannot use host alone',example(main,"script-src 'nonce-Qmx1ZQ==', script-src 'strict-dynamic' https:"),[good],False,True)
    case('wrong strict nonce',example(main,"script-src 'nonce-Qmx1ZQ==', script-src 'strict-dynamic' 'nonce-eA==' https:"),[good],False)
    inline=b'<script nonce="Qmx1ZQ==">\nlet sample={};\nsample.getBoundingClientRect();\n</script>'
    sample=example(inline+SCRIPT,policy="script-src 'strict-dynamic' 'nonce-Qmx1ZQ=='")
    out=probe(binary,cmd,fixed[binary.name],final(sample,[record(expected,b"let control={}; control.querySelector();")]))
    hints=explain(out[15:])
    require(out[:6]==(0,2,2,0,0,2) and hints==[[1,24,'getBoundingClientRect','inline'],
            [2,24,'querySelector','external']],('synthetic diagnosis',out[:7],hints))
    cases['numeric-only labels']=list(out)
    sample=example(b'<script nonce="Qmx1ZQ==">({}).NotAStandardType.prototype;</script>'+SCRIPT,
                   policy="script-src 'strict-dynamic' 'nonce-Qmx1ZQ=='")
    out=probe(binary,cmd,fixed[binary.name],final(sample,[record(expected,b"({}).HTMLIFrameElement.prototype;")]))
    hints=explain(out[15:])
    require(out[:6]==(0,2,2,0,0,2) and hints==[[1,25,'prototype','label only'],
            [2,25,'HTMLIFrameElement','external']],('receiver diagnosis',out[:7],hints))
    cases['standard receiver labels']=list(out)
    print('PASS',len(cases),'isolated delivery cases; checked delivery and bounded numeric diagnosis',flush=True)
    require(fixed==pin(binary))
    return raw,cases
def trial(which,cmd,scmd,fixed,compare=None):
    started=time.monotonic()
    due=started+22.0
    require(fixed==pin())
    raw,meta=acquire(which)
    doc=bytes(raw);del raw
    controls,summary=plan(doc,scmd,fixed[SCAN.name])
    require(fixed==pin() and not summary['broker_declines'] and not summary['overflow'] and controls,
           (which,'static authority',summary))
    print(which,'validated hints',summary,flush=True)
    remaining=MAX-(len(doc)-16)
    resources=[]
    for key in controls:
        require(iso.executable_id(LOADER)==fixed[LOADER.name])
        body=source(doc,key,remaining,due)
        remaining-=len(body)
        resources.append(body)
    require(time.monotonic()<due and fixed==pin())
    print(which,'HTTPS bodies',len(resources),'response record sizes',[len(x) for x in resources],flush=True)
    blob=final(doc,resources)
    before=time.monotonic()
    result=probe(BINARY,cmd,fixed[BINARY.name],blob)
    if compare is not None:compare(which,blob,result)
    rc,n,accepted,missing,denied,faults,phase,called,idx,kind,changes,videos,links,stop,nodes,*diagnostic=result
    require(not (phase&2) or (phase&1))
    require(not (phase&4) or ((phase&3)==3))
    require(fixed==pin())
    now=datetime.now(timezone.utc)
    r=dict(meta,utc=now.isoformat(),pacific=now.astimezone(timezone(-timedelta(hours=8))).isoformat(),
        elapsed_seconds=round((now-START).total_seconds(),3),wall_s=round(time.monotonic()-started,3),
        realm_s=round(time.monotonic()-before,3),status=rc,frame_version=5,candidates=n,diagnostic=explain(diagnostic),
        external=summary,https_external_sizes=[len(x) for x in resources],bytes=len(blob),
        admitted=accepted,external_missing=missing,denied=denied,js_dispatched=called,
        first_issue_script=idx,first_issue_family=kind,reported_errors=faults,commit_blocker=stop,
        entry_nodes=nodes,changed_rows=changes,video_tags=videos,links=links,
        realm_finished=bool(phase&2),dom_commit=bool(phase&4),
        accepted_media_requests=0,advancing_frames=0)
    print(which,'status',rc,'dispatched',called,'admitted',accepted,'errors',faults,'first',idx,kind,
          'stage',phase,'stop',stop,'rows',changes,'video/links',videos,links,flush=True)
    print(which,'issue hints',r['diagnostic'],flush=True)
    return r

def main():
    require(sys.argv[1:] in ([],['--live']))
    fixed=pin()
    cmd=invocation(BINARY);scmd=invocation(SCAN)
    raw,cases=tests(cmd,scmd,fixed)
    if len(sys.argv)==1:return
    data=dict(classification='Headless anonymous static script diagnostic; no playback or search success',
        binaries=fixed,controls=raw,catalog_checks=cases,entries={})
    for target in ('watch','search'):
        data['entries'][target]=trial(target,cmd,scmd,fixed)
        Path('tmp/isolated-bundle.json').write_text(json.dumps(data,indent=2)+'\n')

if __name__=='__main__':main()
