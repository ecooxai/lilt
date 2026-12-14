#!/usr/bin/python3
"""Two local engines, one pinned static CSS reftest manifest, no user sessions."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from PIL import Image, ImageChops
import argparse
import json
import subprocess
import sys
import tempfile
import time
from sample import ROOT, WORK, REV, get, hash_bytes

# Share only the existing scheduler and Linux CPU/RSS sampling code.
import importlib.util
spec=importlib.util.spec_from_file_location('static_harness',ROOT.parent/'wpt'/'run.py')
shared=importlib.util.module_from_spec(spec)
spec.loader.exec_module(shared)
monitor,jobs=shared.monitor,shared.jobs

def capture(engine,out,binary,count):
    nav=json.loads((out/'pages.json').read_text())
    if engine=='chrome':
        subprocess.run(['node',str(ROOT.parent/'dynamic'/'capture.mjs'),
                        out.as_uri(),str(out/'pages.json'),str(out)],check=True,timeout=240)
    else:
        def page(item):
            key,name=item
            try:
                res=subprocess.run([binary,'--screenshot',str(out/(key+'.png')),
                                    '--width','800','--height','600',(out/name).as_uri()],
                                   timeout=30,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
                if res.returncode:
                    (out/(key+'.error')).write_bytes(res.stderr[:500])
            except subprocess.TimeoutExpired:
                (out/(key+'.error')).write_text('timeout')
        with ThreadPoolExecutor(count) as pool:
            list(pool.map(page,nav.items()))

def read(out,key):
    if (out/(key+'.error')).exists():raise ValueError('CLI error')
    with Image.open(out/(key+'.png')) as img:
        if img.size!=(800,600):raise ValueError('wrong size')
        return img.convert('RGBA')

def compare(a,b):
    bands=ImageChops.difference(a,b).split()
    diff=bands[0]
    for band in bands[1:]:diff=ImageChops.lighter(diff,band)
    return 480000-diff.histogram()[0]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('engine',choices=['chrome','lilt'])
    p.add_argument('--binary',type=Path,default=ROOT.parent.parent/'build/lilt')
    args=p.parse_args()
    cfg=json.loads((ROOT/'manifest.json').read_text())
    assert cfg['revision']==REV
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK,prefix=args.engine+'-'))
    print('output:',out,flush=True)
    def pinned(path):
        b=get(path)
        if hash_bytes(b)!=cfg['sha256'][path]:
            raise ValueError('digest mismatch: '+path)
        return path,b
    with ThreadPoolExecutor(4) as pool:
        files=dict(pool.map(pinned,cfg['sha256']))
    for color in ('red','lime'):
        files[color]=f'<!doctype html><div style="background:{color};width:40px;height:40px"></div>'.encode()
    keys={f:f'p{i:03}' for i,f in enumerate(files)}
    nav={}
    for path,key in keys.items():
        nav[key]=key+('.xhtml' if path.endswith(('.xhtml','.xht')) else '.html')
        (out/nav[key]).write_bytes(files[path])
    (out/'pages.json').write_text(json.dumps(nav))
    (out/'keys.json').write_text(json.dumps(keys))
    binary=args.binary.resolve()
    version=hash_bytes(binary.read_bytes()) if args.engine=='lilt' else ''
    count=jobs(args.engine,True)
    before=time.monotonic()
    proc=subprocess.Popen([sys.executable,__file__,'--worker',args.engine,str(out),str(binary),str(count)],
                          start_new_session=True)
    monitor(proc,out)
    elapsed=time.monotonic()-before
    if proc.returncode:raise RuntimeError('capture failed')
    if args.engine=='chrome':version=(out/'version.txt').read_text()
    elif version!=hash_bytes(binary.read_bytes()):raise ValueError('binary changed')
    for name,c in [('red',(255,0,0,255)),('lime',(0,255,0,255))]:
        if read(out,keys[name]).getpixel((20,20))!=c:raise ValueError('negative control')
    rows=[]
    for test,ref in cfg['pairs']:
        row=dict(test=test,reference=ref,status='ERROR')
        rows.append(row)
        try:
            a,b=read(out,keys[test]),read(out,keys[ref])
            row['different_pixels']=compare(a,b)
            empty=any(x.getcolors(1) is not None for x in (a,b))
            row['status']='UNIFORM' if empty else ('FAIL' if row['different_pixels'] else 'MATCH')
        except (OSError,ValueError):pass
    data=dict(engine=args.engine,version=version,revision=REV,jobs=count,elapsed_s=round(elapsed,3),
              counts=dict(Counter(r['status'] for r in rows)),results=rows)
    (out/'results.json').write_text(json.dumps(data,indent=2)+'\n')
    (WORK/(args.engine+'.latest')).write_text(out.name)
    print(args.engine,version[:24],data['counts'],data['elapsed_s'])
if __name__=='__main__':
    if len(sys.argv)>1 and sys.argv[1]=='--worker':
        capture(sys.argv[2],Path(sys.argv[3]),sys.argv[4],int(sys.argv[5]))
    else:main()
