#!/usr/bin/python3
"""Native policy and inert sink controls in one constrained process per page."""
import ctypes,json,struct,subprocess,sys,time
from pathlib import Path
from samples import BOX,SAMPLES
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'pair'))
import run as helpers
from box import iso,worker,verify,require,invocation
BINARY=(BOX/'check').resolve()
CLEAN=Path('build/isolated/clean').resolve()
def one(i,case,cmd,identity,clean):
    require(iso.executable_id(BINARY)==identity and iso.executable_id(CLEAN)==clean,'image changed')
    due=time.monotonic_ns()+2_400_000_000
    p=subprocess.Popen(cmd,cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,
                       stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    pids=[]
    def read(n):
        data=iso.take(p,n*4,due/1e9)
        require(len(data)==n*4,'incomplete '+case.name)
        return struct.unpack('<'+'I'*n,data)
    try:
        require(read(4)==(0x54544631,4194304,8192,40),'profile')
        pid=worker(p.pid,BINARY)
        pids=helpers.hierarchy(pid,p.pid)
        verify(pid,BINARY,identity)
        helpers.same_pipe(pid,p)
        helpers.send(p,struct.pack('<I',i),due)
        ans=read(10);sent=0
        if case.status:
            require(ans==(case.status,)+(0,)*9,case.name+' preflight '+str(ans))
            p.stdin.close()
        else:
            layers=[s.strip() for field in case.policies for s in field.split(',')]
            req=any('require-trusted-types-for' in a.lower() for a in layers)
            lists=sum(a.startswith('trusted-types ') or a=='trusted-types' for a in layers)
            pre=(0,len(layers),int(req),lists,len(case.source)+1)
            require(ans==pre+(0,)*5,case.name+' plan '+str(ans))
            verify(pid,BINARY,identity)
            helpers.same_pipe(pid,p)
            helpers.send(p,case.source,due);sent=len(case.source);p.stdin.close()
            ans=read(10)
            require(ans==pre+(1,0,1,1,case.after+1),case.name+' outcome '+str(ans))
        require(p.wait(timeout=helpers.remainder(due))==0 and p.stdout.read(1)==b'','shutdown')
        require(helpers.reaped(pids,due),'teardown')
        helpers.remainder(due)
        return {'fixture':case.name,'stop':('completed','size','policy')[ans[0]],'bytes_sent':sent,
                'layers':ans[1],'required':bool(ans[2]),'name_lists':ans[3],'packed':ans[4],
                'attempted':ans[5],'faults':ans[6],'document_verified':ans[7]==ans[8]==1,
                'shape':('none','old text','new span')[ans[9]]}
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        if pids:require(helpers.reaped(pids,max(due,time.monotonic_ns()+350_000_000)),'guest remained')
        p.stdin.close();p.stdout.close()

def main():
    require(len(sys.argv)==1,'no arguments')
    require(ctypes.CDLL(None).prctl(36,1,0,0,0)==0,'subreaper')
    cmd=invocation(BINARY)
    identity=iso.executable_id(BINARY);clean=iso.executable_id(CLEAN)
    refs=subprocess.check_output(['/usr/bin/nm',str(BINARY)],timeout=4)
    require(b' JS_Eval' in refs and not any(t in refs for t in (
        b'soup_session_',b'g_spawn_',b'gtk_window_',b'avcodec_',b'mse_start',b'v8_')),'unexpected links')
    rows=[]
    for i,case in enumerate(SAMPLES):
        row=one(i,case,cmd,identity,clean)
        rows.append(row)
        print(case.name,row['stop'],row['shape'],flush=True)
    require(iso.executable_id(BINARY)==identity and iso.executable_id(CLEAN)==clean,'image changed')
    totals={k:sum(r['stop']==k for r in rows) for k in ('completed','size','policy')}
    totals['reaped']=len(rows)
    report={'scope':'Pinned in-memory inert sink controls in private QuickJS. No live site, HTTP, dynamic scripts, or GUI.',
            'sha256':identity,'clean_sha256':clean,'totals':totals,'cases':rows}
    (BOX/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',totals)
if __name__=='__main__':main()
