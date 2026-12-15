#!/usr/bin/python3
"""Pinned offline fixtures. No address, packet path or execution switch."""
import ctypes as C
import hashlib,hmac,json,os,select,struct,subprocess,sys,time
from pathlib import Path
from corpus import CASES,CORPUS,ROOT,make,corpus_hash,U
from keys import PIN
sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
import box
from box import iso,require
HELLO=0x4c504831
ARM=0x4c504131
PREPARED=0x4c505031
COMPLETE=0x4c505231
GUEST=(ROOT/'guest').resolve()
JUDGE=(ROOT/'judge').resolve()
CLEAN=Path('build/isolated/clean').resolve()
NAMES=('discard','inconclusive','late','unrepaired','consistent')
BAD=('wrong challenge','stale','changed signature','mutated packet',
     'wrong role','bad claim','different session','stop after prepare','wrong GO','extra input','reused token')

def remainder(due):
    left=(due-time.monotonic_ns())/1e9
    if left<=0:raise TimeoutError('pair deadline')
    return left

def send(p,data,due):
    view=memoryview(data)
    while view:
        require(select.select([],[p.stdin],[],remainder(due))[1],'write deadline')
        count=os.write(p.stdin.fileno(),view[:select.PIPE_BUF])
        require(count>0,'closed input')
        view=view[count:]

def same_pipe(target,process):
    root=Path('/proc')/str(target)/'fd'
    for fd,pipe in ((0,process.stdin),(1,process.stdout)):
        expected=os.readlink('/proc/self/fd/'+str(pipe.fileno()))
        require(expected.startswith('pipe:[') and os.readlink(root/str(fd))==expected,'pipe ownership')

def hierarchy(pid,top):
    result=[]
    for i in range(5):
        result.append(pid)
        if pid==top:return result
        status=(Path('/proc')/str(pid)/'status').read_text().splitlines()
        pid=int(next(x for x in status if x.startswith('PPid:')).split()[1])
    raise RuntimeError('unexpected process tree')
def present(pid):return (Path('/proc')/str(pid)).exists()

def reaped(pids,due):
    # Bubblewrap may report the payload exit just before a namespace helper
    # disappears from proc. Reap only our own observed, now-adopted children.
    end=min(due,time.monotonic_ns()+350_000_000)
    while True:
        remaining=[]
        for pid in pids:
            try:os.waitpid(pid,os.WNOHANG)
            except ChildProcessError:pass
            if present(pid):remaining.append(pid)
        if not remaining:return True
        if time.monotonic_ns()>=end:return False
        select.select([],[],[],.004)

class Guest:
    def __init__(self,cmd,digest,role,example,session,due,guest=GUEST):
        self.guest=guest
        self.role=role;self.example=example;self.session=session;self.due=due
        self.digest=digest;self.ack=None;self.pids=[]
        self.p=subprocess.Popen(cmd,cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    def receive(self,size):return iso.take(self.p,size,self.due/1e9)
    def identity(self):
        remainder(self.due)
        require(self.p.poll() is None,'guest not running')
        box.verify(self.pid,self.guest,self.digest)
        same_pipe(self.pid,self.p)
    def greet(self):
        greeting=self.receive(32)
        require(len(greeting)==32 and greeting[:16]==U(HELLO,1,32768,7),'guest profile')
        self.challenge=greeting[16:]
        self.pid=box.worker(self.p.pid,self.guest)
        self.pids=hierarchy(self.pid,self.p.pid)
        self.identity()
    def mac(self,label,body):
        return hmac.digest(self.key,label+self.head+body,'sha256')
    def submit(self,sigs,bad,fixture=make):
        blob,self.common=fixture(self.example,self.role)
        require(len(blob)<=32768,'packet maximum')
        sig=bytes.fromhex(sigs[f'{self.example}-{self.role}'])
        challenge=self.challenge;due=self.due
        if bad=='wrong challenge':challenge=os.urandom(16)
        if bad=='stale':due=time.monotonic_ns()-1
        if bad=='changed signature':sig=bytes(64)
        if bad=='mutated packet':blob=blob[:-1]+bytes([blob[-1]^1])
        if bad=='wrong role':
            blob,_=make(self.example,1);sig=bytes.fromhex(sigs[f'{self.example}-1'])
        self.key=os.urandom(32)
        self.head=struct.pack('<4IQ16s16s32s64s',ARM,self.role,self.example,len(blob),due,
                              self.session,challenge,self.key,sig)
        proof=bytes(32) if bad=='bad claim' else self.mac(b'CLAIM',blob)
        send(self.p,self.head+proof+blob,self.due)
    def prepared(self,case):
        data=self.receive(96)
        if not data:return False
        require(len(data)==96 and hmac.compare_digest(data[64:],self.mac(b'READY',data[:64])),
                'preparation receipt')
        n=len(case.order());blocked=int(self.role==1)
        states=case.order().count(4)
        fields=struct.unpack('<8I',data[:32])
        require(fields[:7]==(PREPARED,self.role,self.example,n,case.target,n-blocked-states,blocked+states)
                and 0<fields[7]<=256 and data[32:64]==self.common,'prepared map')
        self.nodes=fields[7]
        self.ack=data
        return True
    def finish(self,go):
        if go:send(self.p,go,self.due)
        self.p.stdin.close()
    def collect(self,expect,case):
        body=self.receive(177)
        code=self.p.wait(timeout=remainder(self.due))
        require(code==expect,('guest disposition',self.role,self.example,code,expect))
        require(self.pids and reaped(self.pids,self.due),('unreaped guest',self.role,self.example))
        if code:
            require(not body,'refusal returned output')
            return None
        require(len(body)==176 and hmac.compare_digest(body[144:],self.mac(b'DONE',body[:144])),
                'outcome receipt')
        fields=struct.unpack('<36I',body[:144])
        require(fields[:4]==(COMPLETE,self.role,self.example,len(case.order())),'outcome binding')
        require(fields[8:8+4*len(case.order()):4]==case.order(),'dispatch metadata')
        return fields
    def close(self):
        if not self.p.stdin.closed:self.p.stdin.close()
        if self.p.poll() is None:
            try:self.p.wait(timeout=.15)
            except subprocess.TimeoutExpired:
                self.p.kill();self.p.wait(timeout=.5)
        self.p.stdout.close()
        require(reaped(self.pids,time.monotonic_ns()+350_000_000),'incomplete teardown')

def audit(case,role,actual):
    # Independent oracle for every predeclared slot. Do NOT use expected
    # codes to choose any worker result, attempted source or consumer.
    phases=case.order()
    symbols='^'+case.sequence+'!'
    rows=[[phase,0,0,0] for phase in phases]
    has_provider=read=False
    started=failures=0
    for phase in (1,3,2):
        for i,key in enumerate(symbols):
            if phases[i]!=phase:continue
            if role==1 and i+1==case.target:
                rows[i][2]=3;continue
            started+=1
            if key in 'pt':has_provider=True
            if key=='q' or key=='r' and has_provider:read=True
            fault=0
            if key=='m' or key=='r' and not has_provider:fault=1
            if key in 'ft' or key=='b' and has_provider or key=='w' and not has_provider:fault=2
            if fault:failures+=1
            rows[i][1:]=[started,2 if fault else 1,fault]
    values=[v for row in rows for v in row]
    require(tuple(actual[4:])==(started,failures,0,2 if read else 1,*values,*([0]*(28-len(values)))),
            ('slot trace',case.name,role))

def assess(target,a,b,due,judge=JUDGE):
    msg=U(target,*a,*b)
    out=subprocess.run([judge],input=msg,capture_output=True,timeout=remainder(due),env={},check=True)
    require(len(out.stdout)==8 and not out.stderr,'decision shape')
    index,consumer=struct.unpack('<II',out.stdout)
    require(index<len(NAMES) and 0<=consumer<=7,'decision vocabulary')
    return NAMES[index],consumer

def execute(cmd,ids,sigs,example,bad='',previous=None,*,review=None):
    guest_image,judge,cases,fixture,inspect=GUEST,JUDGE,CORPUS,make,audit
    if review is not None:
        guest_image,judge,cases,fixture,inspect=review
    start=time.monotonic_ns()
    due=start+2_400_000_000
    session=os.urandom(16)
    case=cases[example-1]
    arms=[]
    try:
        for role in (1,2):
            sid=os.urandom(16) if role==2 and bad=='different session' else session
            arms.append(Guest(cmd,ids[guest_image],role,example,sid,due,guest_image))
        a,b=arms
        for guest in arms:guest.greet()
        require(a.pid!=b.pid and a.challenge!=b.challenge,'unique challenge')
        for guest in arms:guest.submit(sigs,bad if guest is b else '',fixture)
        states=[g.prepared(case) for g in arms]
        equal_map=all(states) and a.nodes==b.nodes and a.common==b.common
        agreed=(equal_map and a.session==b.session==session and a.due==b.due==due and
                a.example==b.example==example and (a.role,b.role)==(1,2) and a.key!=b.key)
        if bad=='different session':
            require(equal_map and not agreed,'cross-session refusal')
        elif case.negative in ('changed common','changed HTML','changed phase'):
            require(all(states) and not agreed,'pair-only mismatch')
        elif case.negative or bad in BAD[:6]:
            require(states==[False,True] if case.negative=='unexpected A grant' else
                    states==[True,False],('admission refusal',case.name,bad,states))
        else:require(agreed,('missing prepared pair',case.name,states))
        for g in arms:
            if g.ack:
                g.identity()
                require(not select.select([g.p.stdout],[],[],.001)[0],'output before GO')
        require(all(iso.executable_id(k)==v for k,v in ids.items()),'identity drift')
        remainder(due)
        dispatch=agreed and not bad and not case.negative
        require(not dispatch or all(states),'unpaired release')
        # Each receipt is private to its own process; no B receipt or
        # candidate bytes are put on the restricted process's input pipe.
        tokens=[]
        if dispatch:
            tokens=[g.mac(b'GO',g.ack) for g in arms]
            for g,t in zip(arms,tokens):g.finish(t)
        else:
            for j,g in enumerate(arms):
                token=b''
                if bad=='wrong GO':token=bytes(32)
                if bad=='reused token':token=previous[j]
                if bad=='extra input':token=g.mac(b'GO',g.ack)+b'!'
                g.finish(token)
        refusal=case.refusal if review and case.negative else 3
        outputs=[g.collect(0 if dispatch else 4 if g.ack else refusal,case) for g in arms]
        require(all(iso.executable_id(k)==v for k,v in ids.items()),'postflight identity')
        if dispatch:
            verdict,consumer=assess(case.target,*outputs,due,judge)
            require(verdict==case.expected,('decision mismatch',case.name,verdict,case.expected))
            for role,actual in enumerate(outputs,1):inspect(case,role,actual)
        else:verdict='discard';consumer=0
        remainder(due)
        row=dict(name=bad or case.name,prepared=states,same_common_map=bool(equal_map),paired=bool(agreed),
                 both_released=dispatch,verdict=verdict,consumer=consumer,
                 reaped=True,ms=round((time.monotonic_ns()-start)/1e6,2))
        if dispatch:
            row.update(candidate=case.target,armA=outputs[0],armB=outputs[1])
        if review is not None:row['rejection_stage']=refusal if case.negative else 0
        return row,tokens
    finally:
        errors=[]
        for g in arms:
            try:g.close()
            except Exception:errors.append(g.role)
        require(not errors,'guest cleanup')

def numeric_controls(row):
    # Independent unit evidence over copies, never presented as live traces.
    # An unreachable turn cannot be interpreted as a successful return.
    a,b=list(row['armA']),list(row['armB'])
    due=time.monotonic_ns()+2_000_000_000
    verdicts={}
    def check(name,x,y,expected):
        result,_=assess(row['candidate'],x,y,due)
        require(result==expected,(name,result))
        verdicts[name]=result
    def changed(d,i,n):
        v=d[:];v[i]=n;return v
    def not_reached(d,slot):
        v=d[:]
        ix=8+(slot-1)*4
        order=v[ix+1]
        v[4]-=1;v[5]-=int(v[ix+2]==2)
        v[ix+1:ix+4]=[0,0,0]
        for j in range(9,9+v[3]*4,4):
            if v[j]>order:v[j]-=1
        return v
    check('A consumer unreached',not_reached(a,3),b,'inconclusive')
    check('B consumer unreached',a,not_reached(b,3),'inconclusive')
    check('candidate not attempted',a,not_reached(b,2),'inconclusive')
    check('ambiguity',a,changed(b,6,1),'inconclusive')
    check('missing read marker',a,changed(b,7,1),'inconclusive')
    check('wrong attempt count',a,changed(b,4,0),'discard')
    check('wrong fault count',changed(a,5,0),b,'discard')
    check('role collision',a,changed(b,1,1),'discard')
    check('descriptor mistaken for return',changed(a,14,1),b,'discard')
    check('terminal mismatch',a,changed(b,18,2),'discard')
    check('slot outside declared count',a,changed(b,34,1),'discard')
    check('phase changed',changed(a,12,2),b,'discard')
    return verdicts

def main():
    require(len(sys.argv)==1 and corpus_hash()==PIN,'pinned test corpus only')
    # PR_SET_CHILD_SUBREAPER applies to this temporary test process only.
    require(C.CDLL(None).prctl(36,1,0,0,0)==0,'supervisor reaping')
    sigs=json.loads((ROOT/'proof.json').read_text())
    ids={binary:iso.executable_id(binary) for binary in (GUEST,JUDGE,CLEAN)}
    cmd=box.invocation(GUEST)
    results=[];prior=None
    for i in range(1,len(CORPUS)+1):
        result,tokens=execute(cmd,ids,sigs,i)
        if i==1:prior=tokens
        results.append(result)
    for bad in BAD:
        result,_=execute(cmd,ids,sigs,1,bad,prior)
        results.append(result)
    unit=numeric_controls(results[0])
    require(all(iso.executable_id(k)==v for k,v in ids.items()),'final image mismatch')
    report=dict(scope='Synthetic only; no URL input, transport, display, credentials or devices',
        inputs=PIN,identity={k.name:v for k,v in ids.items()},
        cases=results,numeric_only=unit)
    Path('tmp/pair-report.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',len(CASES),'joint executions,',len(results)-len(CASES),'pre-dispatch refusals,',
          len(unit),'numeric assessor controls,',2*len(results),'reaped guests')
    print('Decisions:',{key:sum(r['verdict']==key for r in results) for key in NAMES})
if __name__=='__main__':main()
