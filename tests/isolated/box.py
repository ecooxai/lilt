"""Private mount/network/user/PID namespaces around Lilt's input-denying worker."""
from pathlib import Path
import os,sys,time,select,struct,subprocess,hashlib,signal
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'observer'))
import check as iso
from synthetic import examples

require=iso.require
def invocation(binary):
    # Collect dependencies ONLY on our just-built local trusted binary, not downloaded code.
    libs=subprocess.run(['/usr/bin/ldd',str(binary)],env={'PATH':'/usr/bin:/bin'},stdout=subprocess.PIPE,
                        stderr=subprocess.DEVNULL,text=True,check=True,timeout=3).stdout
    files=[]
    for l in libs.splitlines():
        l=l.strip()
        if l.startswith('linux-vdso.so.1'):continue
        path=l.split(' => ')[-1].split(' (0x')[0]
        f=Path(path);st=f.stat()
        require(f.is_absolute() and f.is_file() and f.resolve().is_relative_to('/usr/lib') and
                st.st_uid==0 and not (st.st_mode & 0o022),'dependency not system-owned')
        if path not in files:files.append(path)
    require(2<len(files)<250)
    clean=Path('build/isolated/clean').resolve()
    iso.executable_id(clean)
    cmd=['/usr/bin/bwrap','--unshare-all','--unshare-user','--clearenv','--new-session',
         '--die-with-parent','--cap-drop','ALL','--ro-bind',str(binary),'/lilt','--ro-bind',str(clean),'/clean']
    for path in sorted(files):
        cmd+=['--ro-bind',path,path]
    cmd+=['--remount-ro','/','--','/clean']
    return cmd

def worker(top,binary):
    ids=[top]
    for i in range(4):
        x=ids[-1]
        p=Path('/proc')/str(x)
        if os.path.samefile(p/'exe',binary):return x
        children=(p/'task'/str(x)/'children').read_text().split()
        require(len(children)==1,'worker hierarchy')
        ids.append(int(children[0]))
    raise RuntimeError('child PID not found')

def verify(pid,binary,digest):
    iso.BINARY=binary
    iso.verify(pid,digest)
    root=Path('/proc')/str(pid)
    for ns in ('user','net','mnt','pid','ipc','uts'):
        require(os.readlink(root/'ns'/ns)!=os.readlink(Path('/proc/self/ns')/ns),'namespace '+ns)
    entries={x.name for x in (root/'root').iterdir()}
    require(entries <= {'lilt','clean','usr','lib','lib64'} and 'lilt' in entries, 'mount contents '+str(len(entries)))
    require(not (root/'root'/'dev').exists())
    lines=(root/'net'/'dev').read_text().splitlines()[2:]
    require(len(lines)==1 and lines[0].strip().startswith('lo:') and
            not any(int(x) for x in lines[0].split(':',1)[1].split()),'network isolation')

def admission_fields(a):
    # There is no realm in this image, and no renderer output channel.
    require(len(a)==24 and a[0]==iso.DONE and 0<=a[1]<=4 and a[2]<=96 and
            a[2]==sum(a[3:6]) and a[6]==0 and not any(a[8:14]),'invalid preflight')
    code,total,allowed,missing,denied=a[1:6]
    why,layout,nodes=a[7],a[14],a[15]
    require(why<=16 and layout<=4 and nodes<=256 and total+a[16]<=96 and
            sum(a[17:])==denied,'invalid preflight counts')
    if code in (1,2,3):
        require(not any(a[2:7]) and not any(a[8:]) and
                (1<=why<=9 if code==3 else why==0),'invalid early decision')
        return
    require(10<=why<=16 and 1<=layout<=4 and (code==0)==(why==15),'invalid decision')
    require(not nodes or (allowed and why in (15,16)),'invalid DOM count')
    if why in (15,16):
        require(not missing and not denied and (why==15)==(layout==1) and
                bool(nodes)==bool(allowed),'invalid dry-run success')
    if why==10:require(total+a[16]==96,'invalid slot limit')
    if why==13:require(missing+denied>0,'invalid denial')
    if why==14:require(allowed and not missing and not denied,'invalid wire refusal')

def probe(binary,cmd,digest,payload,timeout=4.5):
    scan=binary.name=='lilt-scan'
    lookups=binary.name=='lilt-lookup'
    receivers=binary.name=='lilt-receiver'
    source_only=binary.name=='lilt-inventory'
    lineage=binary.name=='lilt-lineage'
    operand=binary.name=='lilt-operand'
    order=binary.name=='lilt-synthetic-order'
    flow=binary.name in ('lilt-flow','lilt-sealed-flow')
    admission=binary.name in ('lilt-admission','lilt-watch-admission')
    bundle=binary.name in ('lilt-bundle','lilt-sealed-control') or lookups or receivers or source_only or lineage or operand or flow or order or admission
    v2=binary.name=='lilt-page' or scan or bundle
    expected_ready=(iso.READY[0],3 if scan else 2,iso.READY[2],64) if v2 else iso.READY
    if bundle:expected_ready=(iso.READY[0],5,12*1024*1024,96)
    size=expected_ready[-1]
    due=time.monotonic()+timeout
    p=subprocess.Popen(cmd,cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL,bufsize=0)
    target=None
    try:
        raw=iso.take(p,16,due)
        require(len(raw)==16 and struct.unpack('=4I',raw)==expected_ready,('worker readiness',p.poll()))
        target=worker(p.pid,binary)
        verify(target,binary,digest)
        src=memoryview(payload)
        while src:
            require(select.select([],[p.stdin],[],max(0,due-time.monotonic()))[1],'input deadline')
            n=os.write(p.stdin.fileno(),src[:select.PIPE_BUF])
            require(n>0,'pipe closed');src=src[n:]
        p.stdin.close()
        raw=iso.take(p,size+1,due)
        result=p.wait(timeout=max(.05,due-time.monotonic()))
        require(result==0 and len(raw)==size,('worker result',result,len(raw)))
        answer=struct.unpack('=24I' if bundle else '=16I' if v2 else '=8I',raw)
        require(answer[0]==iso.DONE and answer[1]<=4 and answer[2]<=96 and
            answer[2]==sum(answer[3:6]) and answer[6]<=96 and answer[7]<=31,'result values')
        require(not (Path('/proc')/str(target)).exists(),'worker reaping')
        if scan:
            n=answer[3]
            offsets=answer[8:8+n]
            require(n<=7 and tuple(sorted(set(offsets)))==offsets and
                    all(0<x<len(payload) for x in offsets) and not any(answer[8+n:]),'manifest offsets')
        elif admission:
            admission_fields(answer)
            if binary.name=='lilt-watch-admission':
                require(answer[22]==0,'no asset can be processed by this checker')
        elif source_only:
            # Distinct schema on the code-free analyzer only. No dispatched
            # programs, no run output. Each nibble is four fixed flags for
            # one of the predeclared labels, not a page-defined identifier.
            require(answer[6]==answer[8]==0,'inventory cannot execute')
            if not answer[1]:
                require(answer[3]>=7 and 1<=answer[7]&7<=7,'inventory phase')
                for word in answer[9:]:
                    for bit in range(0,32,4):
                        nibble=word>>bit&15
                        require(not nibble or nibble&3,'inventory vocabulary')
                        require(not nibble&2 or answer[7]&8,'inventory current role')
            else:require(not any(answer[7:]),'unexpected inventory result')
        elif v2:
            started,idx,kind,changes,videos,links,commit,nodes=answer[8:16]
            require(idx<=started<=answer[3] and kind<=63 and changes<=256 and videos<=65536 and
                    links<=65536 and commit<=27 and nodes<=256,'diagnostic bounds')
            if order:
                require(not any(answer[22:]) and answer[16]==(kind<<8|idx),'fixed order event')
                if answer[1]:
                    require(answer[1]==4 and not any(answer[2:]),'canonical synthetic refusal')
                else:
                    require(0<started==answer[3] and not answer[4] and
                            answer[7]&7==7 and not commit and nodes,'complete order trial')
                words=answer[17:22]
                for word in words:
                    if not word:continue
                    turn,slot,phase,source=(word>>s&255 for s in (0,8,16,24))
                    require(word==3<<16 or (0<turn<=started and 1<=slot<=96 and
                            phase in (1,2) and 1<=source<=4),'bounded provider timing')
                if words[0]:
                    require(kind==25 and (words[0]&255)==idx and (words[0]>>16&255)==1 and
                            all((x&255)<idx for x in words[1:3]) and
                            (not words[3] or (words[3]&255)>=idx),'order of observations')
                else:require(not any(words),'no match without a consumer')
            elif bundle:
                last=0;ended=False
                for field in answer[16:]:
                    if not field:ended=True;continue
                    step,why,api,frame=(field>>s & 255 for s in (0,8,16,24))
                    label=(frame<=3 and api<=240) or (lookups and frame in (4,5) and 1<=api<=240 and why==25)
                    if receivers and frame in (6,7) and why==25 and 1<=api<=7:label=True
                    if operand and not last and why==25 and frame==44 and 1<=api<=9:label=True
                    if flow and not last and why==25 and 45<=frame<=54 and 1<=api<=240:label=True
                    if lineage and not last and why==25:
                        if 8<=frame<=13 and 1<=api<=40:label=True
                        if 14<=frame<=43 and 1<=api<=216:label=True
                    require(not ended and last<=step<=started and 1<=why<=63 and label,'issue vocabulary')
                    if not last:require((step,why)==(idx,kind))
                    last=step
                require(bool(answer[16])==bool(kind))
        return answer[1:]
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        if target:
            until=time.monotonic()+0.35
            while (Path('/proc')/str(target)).exists() and time.monotonic()<until:time.sleep(.01)
            require(not (Path('/proc')/str(target)).exists(),'lingering renderer')
        p.stdin.close();p.stdout.close()

def check():
    binary=Path("build/observer/lilt-observer").resolve()
    digest=iso.executable_id(binary);cmd=invocation(binary)
    cases=examples()
    for name in ('apply','load-a','load-b'):
        data,expected=cases[name]
        require(probe(binary,cmd,digest,data)==expected,name)
        print('confined',name,len(data),'bytes approved',flush=True)
    require(digest==iso.executable_id(binary))
    print('PASS: private worker namespaces, no host or device paths, no network, CPU/FD/memory limits, seccomp before input, zero survivors')

if __name__=='__main__':check()
