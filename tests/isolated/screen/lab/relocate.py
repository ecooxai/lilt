#!/usr/bin/python3
"""Bounded, offline startup/relocation tests on the packaged Linux binary."""
from pathlib import Path
import sys,subprocess,os,tempfile,shutil,hashlib,json
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from display import host,run_private,require,now
ROOT=Path('build/isolated/capsule').resolve()
def refused(file,mode,env,status):
    p=subprocess.run([file,mode],env=env,stdin=subprocess.DEVNULL,capture_output=True,cwd='/',timeout=5)
    require(p.returncode==status and not p.stderr and not any(k in p.stdout for k in
        (b'MAPPED',b'ARMED',b'PAINT',b'ISOLATED',b'TLS',b'REAPED')),('unexpected launch',status,p.returncode))
    if status==3:require(p.stdout.startswith(b'INCOMPLETE ') and p.stdout.endswith(b' 1\n'),'rejected role state')
def main():
    env={key:os.environ[key] for key in ('DISPLAY','XAUTHORITY')}
    exe=ROOT/'lilt-lab'
    refused(exe,'stream',{},3)
    refused(exe,'lesson',{'DISPLAY':env['DISPLAY']},3)
    refused(exe,'https://lilt.invalid/',env,2)
    with tempfile.TemporaryDirectory(dir='tmp') as work:
        lab=Path(work).resolve()/'mini'
        lab.mkdir(mode=0o700)
        duplicate=lab/'lilt-lab'
        shutil.copy(exe,duplicate)
        refused(duplicate,'movie',env,3)
        for path in ROOT.iterdir():
            if path!=exe:shutil.copy(path,lab/path.name)
        lab.chmod(0o755)
        refused(duplicate,'stream',env,3)
        lab.chmod(0o700)
        # Only our own second copy is changed. Never boot or execute a
        # substituted role. The package inventory must refuse first.
        prior=(lab/'lilt-guest').read_bytes()
        (lab/'lilt-guest').chmod(0o700)
        (lab/'lilt-guest').write_bytes(b'not a Lilt role\n')
        refused(duplicate,'lesson',env,3)
        (lab/'lilt-guest').write_bytes(prior)
        (lab/'lilt-guest').chmod(0o500)
        require(all(hashlib.sha256(p.read_bytes()).digest()==hashlib.sha256((ROOT/p.name).read_bytes()).digest()
                    for p in lab.iterdir()),'package drift')
        for mode in ('lesson','stream','reload','escape','search'):
            result=subprocess.run([lab/'demo.sh',mode],stdin=subprocess.DEVNULL,capture_output=True,
                env={'PATH':'/usr/bin:/bin'},cwd='/',timeout=20)
            text=result.stdout.decode()
            require(result.returncode==0 and text.count('REAPED')==1 and 'INCOMPLETE' not in text and
                    text.count('MAPPED')==(3 if mode=='search' else 2 if mode=='reload' else 1) and
                    text.count('NAV ')==(2 if mode=='search' else 0) and
                    text.count('KEY ')==(8 if mode=='search' else 0) and
                    text.count('CANCEL')==int(mode in ('reload','escape')) and
                    text.count('MUTED')==int(mode in ('reload','stream','search')),
                    ('fresh install',mode,result.returncode,text[-250:]))
            print('relocated',mode,'pass',flush=True)
    print('PASS 6 prelaunch refusals and 5 isolated launches with only the release directory')
if __name__=='__main__':run_private(__file__,main)
