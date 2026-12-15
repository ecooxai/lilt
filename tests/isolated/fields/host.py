"""Private one-response supervisor. No HTTP inputs, key, paths, or source in output.
A packet digest checks consistency, not origin. Only an exact process identity,
transport validation and the current live pipes provide the provenance chain."""
from pathlib import Path
import ctypes,hashlib,os,struct,subprocess,sys,time

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'pair'))
import run as pair
from box import verify,worker,require,iso,invocation

ROOT=Path('build/isolated/fields').resolve()
CLEAN=ROOT.parent/'clean'
COLLECT=ROOT/'collect'
INSPECT=ROOT/'inspect'
CAP=2<<20
U=lambda *a:struct.pack('<'+'I'*len(a),*a)
RESULT=('reviewed','envelope','parser','structure','capacity','unsupported script','unsupported policy','no scripts')
ISSUES=('none','type','missing nonce','compiler','inline policy','unsupported metadata')
WORDS=('fields','layers','meta','slots','state','inline','external','other',
       'directive_mask','js_path_shape','other_shape','non_js_shape','source_mask',
       'first_slot','first_kind','first_issue','compiled','required','state_bytes','known_bytes')

WATCH=b'https://www.youtube.com/watch?v=aqz-KE-bpKQ'
def select_watch():
    global COLLECT,INSPECT
    COLLECT=ROOT/'watch-document'
    INSPECT=ROOT/'watch-inventory'
def identities():
    return {p.name:iso.executable_id(p) for p in (COLLECT,INSPECT,CLEAN)}
def setup():
    require(ctypes.CDLL(None).prctl(36,1,0,0,0)==0,'subreaper')
    pins=identities()
    cmd=invocation(INSPECT)
    for path in (COLLECT,INSPECT):
        names=subprocess.check_output(['/usr/bin/nm',str(path)],timeout=3)
        require(not any(t in names for t in (b' JS_',b' v8_',b'run_realm',b'observe_transcript',
                    b'g_spawn_',b'gtk_window_',b'avcodec_',b'mse_start',b'run_page')),'runtime')
        if path==INSPECT:
            require(b' tt_compile' in names and b'soup_' not in names and
                    b'g_socket_' not in names and b'g_file_get_contents' not in names,'not a disconnected receiver')
        else:
            require(b'parse_mode' not in names,'collector can parse')
            if path.name=='collect':
                require(b'soup_session_send' in names,'private collector')
            else:
                require(b'soup_session_' not in names and b'g_tls_client_connection_new' in names and
                        b'g_socket_connect' in names,'strict transport')
                if path.name=='watch-document':
                    require(b'g_tls_connection_set_database' not in names and b'g_tls_file_database' not in names and
                            b'g_resolver_lookup_by_name_with_flags' in names,'trust override')
    return pins,cmd

def issue():
    due=(time.monotonic_ns()//1000+12_000_000)*1000
    return due,struct.pack('<Q',due//1000)+os.urandom(16)
def receive(port,cert,work,pins,due,lease):
    require(identities()==pins,'image before collector')
    env=dict(HOME=str(work),XDG_CONFIG_HOME=str(work/'empty'),PATH='/usr/bin:/bin',
             LANG='C.UTF-8',NO_AT_BRIDGE='1')
    public=COLLECT.name=='watch-document'
    require((public and port==443 and cert is None) or
            (not public and port>=1024 and cert is not None),'transport selection')
    argv=[COLLECT] if public else [COLLECT,str(port),cert]
    p=subprocess.Popen(argv,env=env,cwd=work,stdin=subprocess.PIPE,
                       stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,close_fds=True,bufsize=0)
    try:
        # The process stops at the private lease read before any TLS request.
        require(os.path.samefile(f'/proc/{p.pid}/exe',COLLECT) and
                iso.executable_id(Path(f'/proc/{p.pid}/exe'))==pins[COLLECT.name],'collector identity')
        pair.same_pipe(p.pid,p)
        pair.send(p,lease,due)
        p.stdin.close()
        data=bytes(iso.take(p,CAP+1,due/1e9))
        code=p.wait(timeout=pair.remainder(due))
        require(not pair.present(p.pid) and identities()==pins,'collector teardown')
        if code:
            require(2<=code<=10 and not data,'partial result')
            return code,None
        check(data,port,lease)
        require(pair.remainder(due)>2.4,'residual lease')
        return 0,data
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        p.stdin.close();p.stdout.close()

def check(data,port,lease):
    require(type(data)==bytes and 168<len(data)<=CAP and data[:24]==lease,'immutable receipt')
    values=struct.unpack_from('<28I',data,24)
    tag,n,http,status,actual_port,addr,ct,cl,te,body,count,*lengths=values
    require((tag,n,status,actual_port)==(0x4c464431,len(data),200,port) and
            http==11 and 0<count<=16 and 1<=ct<=128 and cl<=7 and te<=7 and
            sum(lengths)+2*(count-1)<=16384 and min(lengths[:count])>0 and not any(lengths[count:]),
            'response header')
    require((port==443)==(INSPECT.name=='watch-inventory'),'wrong inventory')
    url=WATCH if port==443 else f'https://127.0.0.1:{port}/watch?v=aqz-KE-bpKQ'.encode()
    require(addr==len(url) and data[136:136+addr]==url and body and
            addr+ct+cl+te+body+sum(lengths)+168==n and
            hashlib.sha256(memoryview(data)[:-32]).digest()==data[-32:],'response identity and extent')

def numeric(data):
    require(len(data)==104,'result length')
    magic,status,*rest=struct.unpack('<26I',data)
    require(magic==0x4c465331 and status<len(RESULT) and rest[-4:]==[0xffffffff,0,0,0],
            'inventory only')
    r=dict(zip(WORDS,rest[:-4],strict=True))
    if status not in (0,5,6):
        require(not any(r.values()),'data on refusal')
    else:
        scripts=r['inline']+r['external']
        require(1<=r['fields']<=r['fields']+r['meta']<=r['layers']<=16 and
                1<=scripts+r['other']<=r['slots']<=96 and
                r['state']+scripts+r['other']==r['slots'] and 0<=r['required']<=r['compiled']<=scripts and
                r['js_path_shape']+r['other_shape']+r['non_js_shape']==r['external']<=7 and
                r['state']<=r['state_bytes']<=min(r['state']*256*1024,512*1024) and
                r['state_bytes']+r['state']<=r['known_bytes']<=CAP+96 and
                r['directive_mask']<=127 and r['source_mask']<=63,'inventory arithmetic')
        require(r['first_slot']<=r['slots'] and r['first_kind']<=3 and
                r['first_issue']<len(ISSUES),'decision bounds')
        if status==0:
            require(r['first_issue']==r['first_kind']==r['first_slot']==0 and
                    r['compiled']==scripts and not r['other'] and
                    not r['directive_mask'] and not r['source_mask'],'invalid complete profile')
        else:
            require(r['first_slot'] and r['first_kind'] and r['first_issue'] and
                    ((status==5)==(r['first_issue'] in (1,5))),'missing reason')
            kind,why=r['first_kind'],r['first_issue']
            require((0,r['inline'],r['external'],r['other'])[kind]>0 and ((kind==3)==(why==1)) and
                    (why!=4 or kind==1) and (why not in (2,3) or r['compiled']<scripts),
                    'inconsistent reason')
    r['first_issue']=ISSUES[r['first_issue']]
    return dict(status=RESULT[status],**r,external_bytes=None,packed_total=None,assets=0,attempts=0)

def inspect(data,port,pins,cmd,due,lease):
    check(data,port,lease)
    require(identities()==pins and pair.remainder(due)>2.4,'receiver lease')
    stop=min(due,time.monotonic_ns()+2_400_000_000)
    p=subprocess.Popen(cmd,cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL,bufsize=0)
    pids=[]
    try:
        require(iso.take(p,16,stop/1e9)==U(0x4c465231,1,CAP,104),'receiver handshake')
        pid=worker(p.pid,INSPECT)
        pids=pair.hierarchy(pid,p.pid)
        verify(pid,INSPECT,pins[INSPECT.name]);pair.same_pipe(pid,p)
        pair.send(p,lease,stop);pair.send(p,data,stop)
        p.stdin.close()
        raw=iso.take(p,105,stop/1e9)
        code=p.wait(timeout=pair.remainder(stop))
        require(pair.reaped(pids,stop) and identities()==pins,'nested teardown')
        pair.remainder(stop)
        require(code==0,'invalid receiver exit')
        return numeric(raw)
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        if pids:require(pair.reaped(pids,max(stop,time.monotonic_ns()+350_000_000)),'residual process')
        p.stdin.close();p.stdout.close()
