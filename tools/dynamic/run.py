#!/usr/bin/python3
"""Local static-file runs of selected WPT reftests containing synchronous classic scripts."""
import argparse
import concurrent.futures
from hashlib import sha256
import json
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import worker_identity
import re
import subprocess
import tempfile
import time
from PIL import Image,ImageChops

ROOT=Path(__file__).resolve().parent
WORK=ROOT/'.work'
CONFIG=json.loads((ROOT/'manifest.json').read_text())
FILES=CONFIG['sha256']
def acquire(path):
    if not re.fullmatch(r'(?:css|common)/[A-Za-z0-9_./-]+',path) or '..' in path:raise ValueError(path)
    p=WORK/'cases'/path
    if not p.exists():
        p.parent.mkdir(parents=True,exist_ok=True)
        url='https://raw.githubusercontent.com/web-platform-tests/wpt/'+CONFIG['revision']+'/'+path
        body=subprocess.check_output(['curl','-fsS','--retry','1','--max-time','20',url])
        if sha256(body).hexdigest()!=FILES[path]:raise ValueError('download digest failed: '+path)
        p.write_bytes(body)
    body=p.read_bytes()
    if sha256(body).hexdigest()!=FILES[path]:raise ValueError('cache digest failed: '+path)
    return path,body

def compare(a,b):
    d=ImageChops.difference(a,b).split()
    m=d[0]
    for c in d[1:]:m=ImageChops.lighter(m,c)
    return 480000-m.histogram()[0]

def main():
    p=argparse.ArgumentParser()
    p.add_argument('engine',choices=['chrome','lilt'])
    p.add_argument('--binary',type=Path,default=ROOT.parent.parent/'build/lilt')
    p.add_argument('--jobs',type=int,default=1)
    a=p.parse_args()
    if not 1<=a.jobs<=30:raise ValueError('jobs outside 1..30')
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK,prefix=a.engine+'-'))
    print('out',out,flush=True)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        content=dict(pool.map(acquire,FILES))
    keys={p:f'p{i:03}' for i,p in enumerate(FILES)}
    nav={}
    for path,key in keys.items():
        name=key+('.xhtml' if path.endswith(('.xht','.xhtml')) else '.html')
        (out/name).write_bytes(content[path])
        nav[key]=name
    (out/'navigate.json').write_text(json.dumps(nav))
    (out/'input.json').write_text(json.dumps(keys))
    start=time.monotonic()
    records={}
    testpaths={test for test,ref in CONFIG['pairs']}
    if a.engine=='chrome':
        driver=str(ROOT/'capture.mjs')
        subprocess.run(['node',driver,out.as_uri(),str(out/'navigate.json'),str(out)],check=True,timeout=120)
        disabled=out/'disabled'
        disabled.mkdir()
        off_nav={keys[path]:nav[keys[path]] for path in FILES if path in testpaths}
        (out/'negative.json').write_text(json.dumps(off_nav))
        subprocess.run(['node',driver,out.as_uri(),str(out/'negative.json'),str(disabled),'--off'],check=True,timeout=120)
        for key in off_nav:
            (disabled/(key+'.png')).rename(out/(key+'-off.png'))
        version=(out/'version.txt').read_text()
    else:
        worker=worker_identity.selected(a.binary.resolve())
        worker_id=sha256(worker.read_bytes()).hexdigest()
        version=sha256(a.binary.read_bytes()).hexdigest()
        def capture(item):
            path,enabled=item
            key=keys[path]
            png=key+('.png' if enabled else '-off.png')
            args=[str(a.binary.resolve())]
            if enabled and path in testpaths:args+=['--enable-local-scripts']
            args+=['--dump','--width','800','--height','600','--screenshot',str(out/png),(out/nav[key]).as_uri()]
            try:
                r=subprocess.run(args,capture_output=True,timeout=12,text=True,errors='replace')
                (out/(png+'.txt')).write_text((r.stdout+'\n'+r.stderr)[:2000])
                m=re.search(r'\bscripts=(-?\d+)',r.stdout)
                return (path,enabled),(r.returncode,int(m[1]) if m else None)
            except subprocess.TimeoutExpired:
                return (path,enabled),('timeout',None)
        with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
            records=dict(pool.map(capture,[(x,True) for x in FILES]+[(x,False) for x in testpaths]))
        if worker!=worker_identity.selected(a.binary.resolve()) or worker_id!=sha256(worker.read_bytes()).hexdigest() or version!=sha256(a.binary.read_bytes()).hexdigest():raise RuntimeError('binary changed')
    elapsed=time.monotonic()-start
    def image(path,enabled=True):
        with Image.open(out/(keys[path]+('.png' if enabled else '-off.png'))) as im:
            if im.size!=(800,600):raise ValueError('invalid dimensions')
            return im.convert('RGBA')
    rows=[]
    for test,ref in CONFIG['pairs']:
        row=dict(test=test,reference=ref,status='ERROR')
        rows.append(row)
        if records:
            rc,n=records[test,True]
            row.update(scripts=n,off_scripts=records[test,False][1],exit=rc)
            if rc or records[ref,True][0] or records[test,False][0]:continue
        t=image(test)
        r=image(ref)
        row['different_pixels']=compare(t,r)
        row['status']='FAIL' if row['different_pixels'] else 'MATCH'
        if len(t.getcolors(1) or []) or len(r.getcolors(1) or []):row['status']='EMPTY'
        row['changed_vs_scripts_off']=compare(t,image(test,False))
        row['nonblank_pair_match']=row['status']=='MATCH'
        if records and (not n or n<0 or row['off_scripts']!=0):row['status']='SCRIPT_ERROR'
        elif row['status']=='MATCH' and not row['changed_vs_scripts_off']:row['status']='INCONCLUSIVE'
    result=dict(revision=CONFIG['revision'],engine=a.engine,version=version,js_worker=worker.name if records else None,worker=worker_id if records else None,jobs=a.jobs if records else 1,
                elapsed_s=round(elapsed,3),rows=rows)
    print(version[:22],len(rows),sum(x['status']=='MATCH' for x in rows),result['elapsed_s'])
    for x in rows:print(Path(x['test']).stem,x['status'],x.get('scripts'),x.get('changed_vs_scripts_off'))
    encoded=json.dumps(result,indent=2)+'\n'
    (out/'result.json').write_text(encoded)
    (WORK/(a.engine+'.json')).write_text(encoded)

if __name__=='__main__':main()
