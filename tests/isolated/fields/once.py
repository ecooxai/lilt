#!/usr/bin/python3
"""Manual, review-gated, single document only. Never started by a build/test.
Do not launch or repeat without approval of exact images, source and scope."""
from datetime import datetime,timezone
from pathlib import Path
import hashlib,json,os,resource,subprocess,sys,tempfile
import host
from host import require,ROOT
START=datetime(2026,12,14,9,2,7,tzinfo=timezone.utc)

def check_control():
    # The control log binds a reviewed local build; it is not itself consent.
    control=json.loads((ROOT/'synthetic.json').read_bytes())
    require(control['requests']==control['attempts']==control['assets']==0 and
            len(control['results'])==9 and control['exclusive_claim'] is True,'controls incomplete')
    scripts={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(host.HERE.glob('*.py'))}
    require(scripts==control['scripts'],'driver changed')
    host.select_watch()
    pins,cmd=host.setup()
    require(pins==control['binaries'],'images changed')
    return pins,cmd

def one_shot(now):
    # This primary checkout has an actual .git directory. Use an owned,
    # private sibling of git's metadata files, never a disposable build
    # output. Never change any Git-managed metadata or follow symlinks.
    gitdir=os.open('.git',os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW)
    try:
        require(os.fstat(gitdir).st_uid==os.geteuid(),'repository owner')
        name='lilt-document-claims'
        try:
            os.mkdir(name,0o700,dir_fd=gitdir)
            os.fsync(gitdir)
        except FileExistsError:pass
        root=os.open(name,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW,dir_fd=gitdir)
        try:
            st=os.fstat(root)
            require(st.st_uid==os.geteuid() and not (st.st_mode&0o077),'private claim owner')
            fd=os.open('watch-fields-20261215',os.O_WRONLY|os.O_CREAT|os.O_EXCL|os.O_NOFOLLOW,
                       0o600,dir_fd=root)
            with os.fdopen(fd,'w') as f:
                f.write(now.isoformat()+'\n');f.flush();os.fsync(f.fileno())
            os.fsync(root)
        finally:os.close(root)
    finally:os.close(gitdir)

def main():
    require(sys.argv[1:]==['--approved-watch-document-once'],'explicit manual scope required')
    resource.setrlimit(resource.RLIMIT_CORE,(0,0))
    pins,cmd=check_control()
    # Fail even after a partial or unclear attempt. Never retry on timeouts.
    now=datetime.now(timezone.utc)
    one_shot(now)
    result=dict(utc=now.isoformat(),elapsed_seconds=(now-START).total_seconds(),images=pins,
                scope='Anonymous fixed watch document only. No VM, assets, display, media, playback or login.',
                external_bytes=None,packed_total=None,assets=0,attempts=0)
    phase='collector'
    ok=False
    try:
        with tempfile.TemporaryDirectory(dir='tmp') as directory:
            due,lease=host.issue()
            code,packet=host.receive(443,None,Path(directory).resolve(),pins,due,lease)
            if code:
                result['collector_declined']=code
            else:
                phase='receiver'
                report=host.inspect(packet,443,pins,cmd,due,lease)
                del packet
                host.pair.remainder(due)
                require(pins==host.identities(),'process changed')
                result['inventory']=report
                result['duration_ms']=12000-round(host.pair.remainder(due)*1000)
                ok=True
    except (OSError,RuntimeError,TimeoutError,ValueError,subprocess.SubprocessError):
        # Keep no page bytes, policy strings, addresses or error text.
        result['stopped']=phase
    result['ended']=datetime.now(timezone.utc).isoformat()
    with (ROOT/'watch-decision.json').open('x') as out:
        out.write(json.dumps(result,indent=2)+'\n')
    print('INVENTORY' if ok else 'STOP',result.get('inventory',{}).get('status',phase))
    return 0 if ok else 1

if __name__=='__main__':
    try:rc=main()
    except Exception:
        print('STOP: control, identity, claim or output check')
        rc=1
    raise SystemExit(rc)
