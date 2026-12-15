"""Site trial orchestration: no source, headers or cookies stored on disk."""
from pathlib import Path
import os,sys,struct,time,subprocess,hashlib
from box import require,iso

LOADER=Path('build/isolated/loader').resolve()

def acquire(which):
    require(which in ('watch','search'))
    path=LOADER
    digest=iso.executable_id(path)
    p=subprocess.Popen([str(path),which],env={'GIO_USE_VFS':'local','GSETTINGS_BACKEND':'memory'},
        cwd='/',close_fds=True,stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    try:
        data=iso.take(p,16+iso.READY[2]+1,time.monotonic()+13)
        rc=p.wait(timeout=2)
        require(rc==0,(which,'transport refused',rc))
        require(digest==iso.executable_id(path) and 40<len(data)<=iso.READY[2]+16)
        magic,v,n,count,status,hops,ul,ml,cl,bl=struct.unpack('=10I',data[:40])
        require((magic,v,n,count,status,hops)==(0x4f424931,2,len(data)-16,1,200,0))
        require(40+ul+ml+cl+bl==len(data) and ul<128 and 0<ml<32 and cl<=16384 and bl>0)
        policy=bytes(data[40+ul+ml:40+ul+ml+cl]).lower()
        meta=dict(http=status,body_bytes=bl,policy_bytes=cl,policy=bool(policy),
             layers=policy.count(b',')+1,script_elem=b'script-src-elem' in policy,script_src=b'script-src' in policy,default_src=b'default-src' in policy,
             trusted_types=b'require-trusted-types-for' in policy,nonce=b"'nonce-" in policy,
             sandbox=b'sandbox' in policy,strict_dynamic=b"'strict-dynamic'" in policy,
             redirect_count=0)
        return data,meta
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        p.stdout.close()
if __name__=='__main__':
    require(sys.argv[1:]==['--metadata'])
    for target in ('watch','search'):
        print(target,acquire(target)[1],flush=True)
