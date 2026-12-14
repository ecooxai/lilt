#!/usr/bin/python3
"""Build-time only, for the current Linux host's reviewed C binaries."""
from pathlib import Path
import sys,subprocess,os,stat,hashlib,json
offline=sys.argv[1:2]==['--offline']
still=sys.argv[1:2]==['--still']
partial=sys.argv[1:2]==['--partial']
bound=sys.argv[1:2]==['--bound']
files=sys.argv[2:] if offline or still or partial or bound else sys.argv[1:]
profile='bound' if bound else 'partial' if partial else 'still' if still else 'presenter' if offline else 'capsule'
root=Path('build/isolated')/profile
root.mkdir(mode=0o700,parents=True,exist_ok=True)
if root.is_symlink() or (root.stat().st_mode&0o077) or root.stat().st_uid!=os.geteuid():
    raise ValueError('unsafe package directory')
binaries=('lilt-lab-view','lilt-origins','lilt-guest','lilt-bridge','clean',
          'lilt-screen-clock','lilt-screen-player','lilt-progress','lilt-media')
if offline:binaries=('lilt-screen-viewer','lilt-composed','clean')
if still:binaries=('lilt-screen-viewer','lilt-still-guest','clean')
if bound:binaries=('lilt-screen-viewer','lilt-bound-guest','clean')
if partial:binaries=('lilt-screen-viewer','lilt-partial-guest','clean')
if tuple(Path(x).name for x in files)!=binaries:raise ValueError('unexpected archive member')
def regular(p):
    st=p.stat()
    if not stat.S_ISREG(st.st_mode) or st.st_mode&0o6022 or st.st_uid not in (0,os.geteuid()):
        raise ValueError('unexpected executable ownership')
rows=[]
for x in files:
    p=Path(x)
    if p.is_symlink():raise ValueError('unreviewed binary')
    regular(p)
    out=root/p.name
    copy=out.with_suffix('.new')
    with copy.open('xb') as f:f.write(p.read_bytes())
    copy.chmod(0o500)
    copy.replace(out)
    digest=hashlib.sha256(out.read_bytes()).hexdigest()
    if digest!=hashlib.sha256(p.read_bytes()).hexdigest():raise ValueError('copy mismatch')
    rows.append('    {"'+p.name+'","'+digest+'"}')
image=root/(binaries[1] if len(binaries)==3 else 'lilt-guest')
libs=subprocess.run(['/usr/bin/ldd',str(image)],env={'PATH':'/usr/bin:/bin'},stdout=subprocess.PIPE,
                    stderr=subprocess.DEVNULL,text=True,check=True,timeout=3).stdout
paths=set()
for line in libs.splitlines():
    line=line.strip()
    if line.startswith('linux-vdso.so.1'):continue
    path=line.split(' => ')[-1].split(' (0x')[0]
    p=Path(path);regular(p)
    if not p.is_absolute() or not p.resolve().is_relative_to('/usr/lib') or p.stat().st_uid!=0:
        raise ValueError('unexpected dependency')
    paths.add(path)
if not 2<len(paths)<250:raise ValueError('unexpected VM dependencies')
text='static const Image images[]={\n'+',\n'.join(rows)+'\n};\n'
text+='static const char *const libs[]={\n'+',\n'.join(json.dumps(x) for x in sorted(paths))+'\n};\n'
(Path('build/isolated/screen')/('package.h' if profile=='capsule' else profile+'.h')).write_text(text)
print('private package:',len(rows),'binary peers,',len(paths),'verified system-library binds')
