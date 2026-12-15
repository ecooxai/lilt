"""End-to-end check: a signed generated page, one asset, or a refusal."""
import ctypes,json,struct,subprocess,sys,time
from pathlib import Path
from lesson import BOX,CASES,UNIT,MAGIC,PACK,metadata,digest
from seal import PIN
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'pair'))
import run as helpers
from box import iso,worker,verify,require,invocation

BINARY=(BOX/'transfer').resolve()
CLEAN=Path('build/isolated/clean').resolve()
OUTCOME=('complete','signature','envelope','fields','policy','map',
         'size','digest','integrity','packing','realm','commit')
def flip(s):
    return s[:-1]+bytes([s[-1]^1])
def one(i,tag,cmd,identity,clean):
    case=CASES[i];raw,extent=metadata(i)
    require(iso.executable_id(BINARY)==identity and iso.executable_id(CLEAN)==clean,'image changed')
    due=time.monotonic_ns()+2_400_000_000
    p=subprocess.Popen(cmd,cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,
                       stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    pids=[]
    def read(n):
        data=iso.take(p,n*4,due/1e9)
        require(len(data)==n*4,'incomplete '+case.name)
        return struct.unpack('<'+'I'*n,data)
    def valid():
        verify(pid,BINARY,identity)
        helpers.same_pipe(pid,p)
        helpers.remainder(due)
    try:
        require(read(4)==(MAGIC,PACK,32768,48),'profile')
        pid=worker(p.pid,BINARY)
        pids=helpers.hierarchy(pid,p.pid)
        valid()
        if case.modify=='signature':tag=flip(tag)
        if case.modify=='header':
            raw=raw.replace(b'trusted-types note',b'trusted-types test')
            require(raw!=metadata(i)[0],'unchanged test input')
        helpers.send(p,struct.pack('<QII',due,i,len(raw))+tag+raw,due)
        pre=read(12)
        sent=0
        if 0<case.stop<=6:
            require(pre==(case.stop,)+(0,)*11,case.name+' preflight '+str(pre))
            p.stdin.close();out=pre
        else:
            lists=sum('trusted-types ' in s for s in case.fields)
            summary=(3,3,1,lists,4,extent,len(UNIT))
            require(pre==(0,)+summary+(0,)*4,case.name+' preflight '+str(pre))
            valid()
            data=flip(UNIT) if case.modify=='asset' else UNIT
            helpers.send(p,data,due);sent=len(data);p.stdin.close()
            out=read(12)
            expected=(0,0,0,0) if case.stop else (3,0,1,case.after+1)
            require(out==(case.stop,)+summary+expected,case.name+' result '+str(out))
        require(p.wait(timeout=helpers.remainder(due))==0 and p.stdout.read(1)==b'','shutdown')
        require(helpers.reaped(pids,due),'teardown')
        helpers.remainder(due)
        return {'fixture':case.name,'outcome':OUTCOME[out[0]],'asset_bytes_sent':sent,'fields':out[1],
                'layers':out[2],'require_typed_markup':bool(out[3]),'lists':out[4],'original_slots':out[5],
                'packed':out[6],'attempted':out[8],'faults':out[9],'document_marker':bool(out[10]),
                'shape':('none','old text','new span')[out[11]]}
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        if pids:require(helpers.reaped(pids,max(due,time.monotonic_ns()+350_000_000)),'guest remained')
        p.stdin.close();p.stdout.close()

def main():
    require(len(sys.argv)==1 and digest()==PIN,'fixture set')
    tags=json.loads((BOX/'lesson.proofs').read_text())
    require(len(tags)==len(CASES) and all(len(k)==128 for k in tags),'proofs')
    require(ctypes.CDLL(None).prctl(36,1,0,0,0)==0,'subreaper')
    cmd=invocation(BINARY)
    identity=iso.executable_id(BINARY);clean=iso.executable_id(CLEAN)
    syms=subprocess.check_output(['/usr/bin/nm',str(BINARY)],timeout=4)
    require(b' JS_Eval' in syms and b' crypto_sign_verify_detached' in syms and
            not any(t in syms for t in (b'soup_session_',b'g_spawn_',b'gtk_window_',b'avcodec_',
                                         b'mse_start',b'v8_')),'unexpected links')
    rows=[]
    for i,tag in enumerate(tags):
        row=one(i,bytes.fromhex(tag),cmd,identity,clean)
        rows.append(row)
        print(row['fixture'],row['outcome'],row['shape'],flush=True)
    require(iso.executable_id(BINARY)==identity and iso.executable_id(CLEAN)==clean,'image changed')
    totals={'completed':sum(r['document_marker'] for r in rows),
            'denied_before_asset':sum(not r['asset_bytes_sent'] for r in rows),
            'denied_at_asset':sum(bool(r['asset_bytes_sent']) and not r['attempted'] for r in rows),
            'attempted':sum(r['attempted'] for r in rows),'faults':sum(r['faults'] for r in rows),
            'reaped':len(rows)}
    require(tuple(totals.values())==(5,14,2,15,0,21),'coverage')
    report={'scope':'Disconnected signed fixture. No HTTPS, public data, viewer or active URL handling.',
            'sha256':identity,'clean_sha256':clean,'fixture_sha256':PIN,'totals':totals,'cases':rows}
    (BOX/'transfer.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',totals)
if __name__=='__main__':main()
