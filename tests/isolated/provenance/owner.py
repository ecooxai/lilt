"""One-run private owner. Receipts and keys stay in memory. The only
authority is an ephemeral local server manifest scoped to one TLS port.
Inspection informs a grant; it can never supply a path or grant itself."""
from pathlib import Path
import ctypes,hashlib,os,re,struct,subprocess,sys,time
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'fields'))
import host
from host import iso,pair,require,U,worker,verify,invocation
ROOT=Path('build/isolated/provenance').resolve()
RAW,REVIEW,START,UNIT=(ROOT/n for n in ['raw','review','start','unit'])
IMAGES=(host.CLEAN,host.COLLECT,host.INSPECT,RAW,REVIEW,START,UNIT)
TX=0x50525631
LIMIT=2<<20
MAX=12<<20
ROW=96
NAMES='status first slots assets states fields meta layers known nodes'.split()
METRICS='code first slots packed attempts faults throw_slot throw_turn initial attached paint buttons taps ack changed frames'.split()
def sha(buf):return hashlib.sha256(buf).digest()
def images():return {p.name:iso.executable_id(p) for p in IMAGES}
def setup():
    require(host.COLLECT.name=='collect' and host.INSPECT.name=='inspect' and
            ctypes.CDLL(None).prctl(36,1,0,0,0)==0,'private subreaper')
    for b in IMAGES[1:]:
        symbols=subprocess.check_output(['/usr/bin/nm',str(b)],timeout=4)
        vm=b' JS_Eval' in symbols
        http=b'soup_session_send' in symbols
        require(vm==(b==START) and http==(b in (host.COLLECT,UNIT)),'capability split')
        if not http:
            require(not any(k in symbols for k in (b'soup_',b'g_socket_',b'g_spawn_',b'gtk_window_',
                            b'v8_',b'avcodec_',b'mse_start',b'g_file_get_contents')),'disconnected only')
            require(b' tt_compile' in symbols and (b'parse_mode' in symbols)==(b!=RAW),'distinct validators')
    return images(),{b:invocation(b) for b in (RAW,REVIEW,START)}

def parse_envelope(packet,lease,port,path=None):
    require(type(packet)==bytes and 168<len(packet)<=LIMIT and packet[:24]==lease,'receipt owner')
    tag,n,http,status,at,ul,ct,cl,te,b,count,*lengths=struct.unpack_from('<28I',packet,24)
    uri=f'https://127.0.0.1:{port}'.encode()+(path if path else b'/watch?v=aqz-KE-bpKQ')
    mime=(b'text/javascript' if path else b'text/html')+b'; charset=utf-8'
    require((tag,n,status,at,ul,ct)==(0x4c464131 if path else 0x4c464431,len(packet),200,
             port,len(uri),len(mime)) and http in (10,11,20) and b and
             ((count==0) if path else (1<=count<=16)) and
             all(lengths[:count]) and not any(lengths[count:]) and sum(lengths)<=16384 and
             n==168+ul+ct+cl+te+b+sum(lengths) and sha(packet[:-32])==packet[-32:],'receipt shape')
    h=136+ul+ct
    require(packet[136:h]==uri+mime and ((cl>0 and te==0 and packet[h:h+cl]==str(b).encode()) or
            (cl==0 and te==7 and http==11 and packet[h:h+7]==b'chunked') or
            (not cl and not te and http==20)),'parsed response')
    return packet[-32-b:-32],count

def retrieve(work,port,lease,path,due,pins):
    require(images()==pins and pair.remainder(due)>2.4 and
            re.fullmatch(rb'/packs/[0-9a-f]{16}-[1-7]\.js',path),'resource eligibility')
    env=dict(HOME=str(work),XDG_CONFIG_HOME=str(work/'empty'),PATH='/usr/bin:/bin',
             LANG='C.UTF-8',NO_AT_BRIDGE='1')
    p=subprocess.Popen([UNIT,str(port),work/'root.pem'],cwd=work,env=env,close_fds=True,
            stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    try:
        image=Path(f'/proc/{p.pid}/exe')
        require(os.path.samefile(image,UNIT) and iso.executable_id(image)==pins[UNIT.name],'unit identity')
        pair.same_pipe(p.pid,p)
        pair.send(p,lease+path,due);p.stdin.close()
        raw=bytes(iso.take(p,LIMIT+1,due/1e9))
        code=p.wait(timeout=pair.remainder(due))
        require(not pair.present(p.pid) and images()==pins,'unit teardown')
        if code:
            require(2<=code<=10 and not raw,'partial unit')
            return code,None
        parse_envelope(raw,lease,port,path)
        return code,raw
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1);p.stdin.close();p.stdout.close()

def unit_tag(lease,packet,slot,path):
    return lease[:8]+sha(b'UNIT'+lease+sha(packet)+U(slot)+path)[:16]

class Issuer:
    def __init__(self,pins,cmd,port,work,allowed,*,tap):
        require(port>=1024 and 1<=len(allowed)<=7 and images()==pins,'local server')
        self.pins=pins;self.cmd=cmd;self.port=port;self.work=work
        self.allowed=frozenset(p.encode('ascii') for p in allowed)
        require(len(self.allowed)==len(allowed) and
                all(re.fullmatch(rb'/packs/[0-9a-f]{16}-[1-7]\.js',p) for p in self.allowed),
                'private grant manifest')
        self.due,self.lease=host.issue()
        self.tap=bool(tap);self.stage='new'
        self.api=ctypes.CDLL('libsodium.so.23')
        self.key=ctypes.create_string_buffer(64)
        vk=ctypes.create_string_buffer(32)
        require(not self.api.crypto_sign_seed_keypair(vk,self.key,os.urandom(32)),'transaction identity')
        self.verify=vk.raw
        self.packets=[];self.peers=0
    def close(self):
        self.api.sodium_memzero(self.key,ctypes.c_size_t(64))
        self.stage='spent';self.packets=()
    def __enter__(self):return self
    def __exit__(self,*args):self.close()
    def guest(self,binary,request):
        require(pair.remainder(self.due)>2.4 and images()==self.pins,'nested lease')
        stop=min(self.due,time.monotonic_ns()+2_400_000_000)
        challenge=self.lease+struct.pack('<Q',stop)+self.verify
        mode=binary==START
        n=64 if mode else 3112
        p=subprocess.Popen(self.cmd[binary],cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
        pids=[]
        try:
            hello=U(TX+(2 if binary==RAW else 0),4<<20,MAX if mode else LIMIT,n)
            require(iso.take(p,16,stop/1e9)==hello,'handshake')
            pid=worker(p.pid,binary);pids=pair.hierarchy(pid,p.pid)
            verify(pid,binary,self.pins[binary.name]);pair.same_pipe(pid,p)
            pair.send(p,challenge,stop)
            require(iso.take(p,4,stop/1e9)==U(TX+1),'authority bound before data')
            verify(pid,binary,self.pins[binary.name]);pair.same_pipe(pid,p)
            parts,cancel=request(challenge)
            for part in parts:
                require(type(part)==bytes,'mutable handoff')
                pair.send(p,part,stop)
            p.stdin.close()
            raw=bytes(iso.take(p,n+1,stop/1e9))
            code=p.wait(timeout=pair.remainder(stop))
            require(pair.reaped(pids,stop) and images()==self.pins,'guest teardown')
            pair.remainder(stop)
            self.peers+=1
            require((code==6 and not raw) if cancel else (not code and len(raw)==n),
                    ('terminal status',binary.name,code,len(raw)))
            return raw
        finally:
            if p.poll() is None:p.kill()
            p.wait(timeout=1)
            if pids:require(pair.reaped(pids,max(stop,time.monotonic_ns()+350_000_000)),'orphan')
            p.stdin.close();p.stdout.close()
    def review(self,*,disagree=False):
        require(self.stage=='new' and images()==self.pins,'review once')
        self.stage='held'
        base=host.identities()
        require(all(self.pins.get(k,v)==v for k,v in base.items()),'field image')
        rc,packet=host.receive(self.port,self.work/'root.pem',self.work,base,self.due,self.lease)
        require(not rc,'no document')
        body,count=parse_envelope(packet,self.lease,self.port)
        payload=lambda _:([U(len(packet)),packet],False)
        witness=self.guest(RAW,payload)
        actual=self.guest(REVIEW,payload)
        data=dict(zip(NAMES,struct.unpack_from('<10I',actual),strict=True))
        if actual[:4]!=U(0) or witness[:4]!=U(0):
            require(not any(actual[8:]) and not any(witness[8:]) and actual[:8]==witness[:8],
                    'ordinals differ on refusal')
            return dict(stage='preflight refused',code=data['status'],
                        raw=struct.unpack_from('<I',witness)[0],first=data['first'])
        if disagree:witness=witness[:56]+U(0)+witness[60:]
        if actual[:36]!=witness[:36] or actual[40:]!=witness[40:]:
            return dict(stage='maps disagree')
        k=data['slots']
        require(0<k<=ROW and data['fields']==count and 1<=data['assets']<=7 and
                1<=data['nodes']<=256 and not data['first'] and not any(actual[40+32*k:]),
                'map size')
        routes=[];last=0;known=0;inert=0
        for i in range(k):
            slot,begin,start,end,parent,role,at,length=struct.unpack_from('<8I',actual,40+32*i)
            require(i+1==slot and last<=begin<start<=end<=len(body)-9 and
                    body[begin:begin+7].lower()==b'<script' and body[start-1]==62 and
                    body[end:end+9].lower()==b'</script>' and
                    (parent in (0xffffffff,0xfffffffe) or (parent<begin and body[parent]==60)) and
                    0<=role<=4,'raw original span')
            last=end+9
            if role>=2:
                require(start==end and begin<at<at+length<start and length==28,'source extent')
                route=body[at:at+length]
                if route not in self.allowed:return dict(stage='not granted',first=slot)
                require(route not in {path for _,path in routes},'single-use authority')
                routes.append((slot,route))
            else:
                require(not at and not length and end>start,'inline span')
                known+=end-start+1;inert+=int(role==1)
        require(len(routes)==data['assets']==len(self.allowed) and known==data['known'] and
                inert==data['states'] and known+2*len(routes)<=4<<20,'map accounting')
        self.catalog=actual;self.routes=tuple(routes);self.packets=[(0,packet)]
        self.known=known;self.packed=known
        self.stage='authorized'
        return dict(stage='admitted',**data)
    def assets(self):
        require(self.stage=='authorized','not authorized')
        self.stage='acquiring';total=len(self.packets[0][1])
        for slot,path in self.routes:
            grant=unit_tag(self.lease,self.packets[0][1],slot,path)
            rc,packet=retrieve(self.work,self.port,grant,path,self.due,self.pins)
            if rc:return dict(stage='transport refused',slot=slot,code=rc)
            body,_=parse_envelope(packet,grant,self.port,path)
            self.packed+=len(body)+1;total+=len(packet)
            if total>MAX or self.packed>4<<20:
                return dict(stage='budget refused',slot=slot)
            self.packets.append((slot,packet))
        self.packets=tuple(self.packets)
        self.stage='collected'
        return dict(stage='complete',packed=self.packed)
    def start(self,*,negative=''):
        require(self.stage=='collected' and len(self.packets)==len(self.routes)+1 and
                type(self.packets)==tuple and all(type(p)==bytes for _,p in self.packets),
                'one immutable assignment only')
        self.stage='spent'
        def issue(challenge):
            packets=list(self.packets)
            if negative=='swapped':
                packets[1],packets[2]=(packets[1][0],packets[2][1]),(packets[2][0],packets[1][1])
            digest=sha(self.catalog)
            if negative=='changed plan':digest=sha(digest)
            n=len(packets)
            header=(challenge+U(TX,n,self.port,sum(len(p) for _,p in packets),int(self.tap),0)+digest+
                    b''.join(U(len(p),i)+sha(p) for i,p in packets)+bytes(40*(8-n)))
            require(len(header)==440,'assignment')
            sig=ctypes.create_string_buffer(64)
            require(not self.api.crypto_sign_detached(sig,None,header,ctypes.c_ulonglong(len(header)),self.key)
                    and not self.api.crypto_sign_verify_detached(sig,header,ctypes.c_ulonglong(len(header)),
                                                                  self.verify),'role signature')
            self.api.sodium_memzero(self.key,ctypes.c_size_t(64))
            if negative=='bad signature':return [bytes(64)+header],False
            payload=[p for _,p in packets]
            if negative=='changed commit':
                p=payload[-1]
                payload[-1]=p[:-1]+bytes([p[-1]^1])
            if negative=='cancel':return [sig.raw+header,payload[0]],True
            return [sig.raw+header,*payload],False
        result=self.guest(START,issue)
        if not result:return dict(stage='cancel')
        row=dict(zip(METRICS,struct.unpack('<16I',result),strict=True))
        return dict(stage='evaluated' if not row['code'] else 'rejected',**row)
