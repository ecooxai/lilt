#!/usr/bin/python3
"""Minimal Linux comparator for a pinned static single-reference WPT subset."""
import argparse
import concurrent.futures
import base64
import hashlib
import http.server
import json
import os
from pathlib import Path
import re
import subprocess as sp
import tempfile
import threading
import time
from PIL import Image, ImageChops

ROOT=Path(__file__).resolve().parent
WORK=ROOT/'.work'
SUITE=os.getenv('LILT_TEST_SUITE','wpt')
if SUITE not in ('wpt','blink'):
    raise ValueError("LILT_TEST_SUITE must be wpt or blink")
CONFIG=json.loads((ROOT/('manifest.json' if SUITE=='wpt' else 'blink.json')).read_text())
FILES=CONFIG['sha256']
NEG={'red.html':b'<!doctype html><style>div {width:60px;height:60px;background:red}</style><div></div>',
     'green.html':b'<!doctype html><style>div {width:60px;height:60px;background:green}</style><div></div>'}
KEYS={p:f'p{n:03}' for n,p in enumerate(list(FILES)+list(NEG))}
def acquire(p):
    assert re.fullmatch(r'(?:css|third_party/blink/web_tests/fast)/[a-zA-Z0-9._/-]+', p) and '..' not in p.split('/')
    path=WORK/'cases'/p
    if not path.exists():
        path.parent.mkdir(parents=True,exist_ok=True)
        url='https://raw.githubusercontent.com/web-platform-tests/wpt/'+CONFIG['revision']+'/'+p
        if SUITE=='blink':
            url='https://chromium.googlesource.com/chromium/src/+/'+CONFIG['revision']+'/'+p+'?format=TEXT'
        blob=sp.check_output(['curl','-fsS','--retry','2','--max-time','20',url])
        if SUITE=='blink':blob=base64.b64decode(blob,validate=True)
        if hashlib.sha256(blob).hexdigest()!=FILES[p]:
            raise ValueError('Downloaded bytes do not match WPT pin: '+p)
        path.write_bytes(blob)
    b=path.read_bytes()
    if hashlib.sha256(b).hexdigest()!=FILES[p]:
        raise ValueError('Cached bytes do not match WPT pin: '+p)
    return p,b

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def do_GET(self):
        p=self.path.lstrip('/')
        if p not in self.server.content:
            self.send_error(404)
            return
        mime='application/xhtml+xml' if p.endswith(('.xht','.xhtml')) else 'text/html'
        b=self.server.content[p]
        self.send_response(200)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(b)))
        self.end_headers()
        self.wfile.write(b)
        self.server.seen.add(p)

def monitor(p,out):
    samples=[]
    last_t=time.monotonic()
    last_ticks=0
    while p.poll() is None:
        rss=ticks=0
        for path in Path('/proc').glob('[0-9]*/stat'):
            try:
                fields=path.read_text().rsplit(')',1)[1].split()
                if int(fields[2])==p.pid:
                    ticks+=sum(map(int,fields[11:15]))
                    rss+=int(fields[21])
            except (ValueError,IndexError,OSError):
                continue
        now=time.monotonic()
        samples.append({'time_s':round(now,3),'rss_KiB':rss*os.sysconf('SC_PAGE_SIZE')//1024,
            'cpu_approx_pct':round(100*max(ticks-last_ticks,0)/os.sysconf('SC_CLK_TCK')/(now-last_t),1)})
        last_t=now
        last_ticks=ticks
        try:p.wait(1)
        except sp.TimeoutExpired:pass
    (out/'usage.json').write_text(json.dumps(samples,indent=2)+'\n')

def jobs(engine,local):
    if engine!='lilt' or not local:
        return 1
    requested=int(os.getenv('LILT_JOBS','1'))
    if requested<1:
        raise ValueError('LILT_JOBS must be positive')
    limit=min(30,len(os.sched_getaffinity(0)))
    root=Path('/sys/fs/cgroup')
    v2=root/'cpu.max'
    if v2.exists():
        quota,period=v2.read_text().split()
        if quota!='max':limit=min(limit,max(1,int(quota)//int(period)))
    else:
        for sub in ['cpu','cpu,cpuacct','cpuacct,cpu']:
            q=root/sub/'cpu.cfs_quota_us'
            if q.exists() and int(q.read_text())>0:
                limit=min(limit,max(1,int(q.read_text())//int((q.parent/'cpu.cfs_period_us').read_text())))
                break
    for line in Path('/proc/self/cgroup').read_text().splitlines():
        _,controllers,location=line.split(':',2)
        if '..' in Path(location).parts:
            continue
        if controllers=='':
            base=root
        elif 'cpu' in controllers.split(','):
            base=root/'cpu'
        else:
            continue
        sub=base/location.lstrip('/')
        while sub!=base and base in sub.parents:
            if (sub/'cpu.max').is_file():
                q,p=(sub/'cpu.max').read_text().split()
                if q!='max':limit=min(limit,max(1,int(q)//int(p)))
            if (sub/'cpu.cfs_quota_us').is_file():
                q=int((sub/'cpu.cfs_quota_us').read_text())
                if q>0:limit=min(limit,max(1,q//int((sub/'cpu.cfs_period_us').read_text())))
            sub=sub.parent
    return min(requested,limit)

def render(engine,binary,out,base):
    (out/'input.json').write_text(json.dumps({v:k for k,v in KEYS.items()}))
    if base.startswith('file:'):
        flat={v:v+('.xhtml' if k.endswith(('.xht','.xhtml')) else '.html') for k,v in KEYS.items()}
        (out/'navigate.json').write_text(json.dumps(flat))
    else:
        flat={v:k for k,v in KEYS.items()}
        (out/'navigate.json').write_text(json.dumps(flat))
    if engine=='chrome':
        sp.run(['node',str(ROOT/'capture.mjs'), base,str(out/'navigate.json'),str(out)],check=True,timeout=180)
    else:
        def capture(item):
            key,url=item
            sp.run([binary,'--screenshot',str(out/(key+'.png')),'--width','800','--height','600',base+'/'+url],
                    check=True,timeout=30)
        with concurrent.futures.ThreadPoolExecutor(jobs(engine,base.startswith('file:'))) as pool:
            list(pool.map(capture,flat.items()))

def evaluate(out):
    def get(p):
        with Image.open(out/(KEYS[p]+'.png')) as img:
            if img.size!=(800,600):
                raise RuntimeError(f'invalid size: {p} {img.size}')
            return img.convert('RGBA')
    r,g=get('red.html'),get('green.html')
    if r.getpixel((26,26))!=(255,0,0,255) or g.getpixel((26,26))!=(0,128,0,255):
        raise RuntimeError('Failed mandatory negative control: different red/green fixture')
    rows=[]
    for a,b in CONFIG['pairs']:
        t,ref=get(a),get(b)
        d=ImageChops.difference(t,ref).split()
        mx=d[0]
        for c in d[1:]:mx=ImageChops.lighter(mx,c)
        diff=800*600-mx.histogram()[0]
        valid=all(len(x.getcolors(1) or [])!=1 for x in (t,ref))
        rows.append({'test':a,'reference':b,'different_pixels':diff,
            'status':'EMPTY' if not valid else ('FAIL' if diff else 'MATCH')})
    return rows

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file',action='store_true',help='use file: URLs for both browsers, mapping xht extension to xhtml')
    parser.add_argument('engine',choices=('chrome','lilt'))
    parser.add_argument('--lilt',type=Path,default=ROOT.parent.parent/'build/lilt')
    opts=parser.parse_args()
    engine=opts.engine
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(prefix=SUITE+'-'+engine+'-',dir=WORK))
    print('output:',out,flush=True)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        content=dict(pool.map(acquire,FILES))
    content.update(NEG)
    with http.server.ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
        server.content=content
        server.seen=set()
        th=threading.Thread(target=server.serve_forever,daemon=True)
        th.start()
        base='http://127.0.0.1:'+str(server.server_port)
        if opts.file:
            pages=out/'files'
            pages.mkdir()
            for path,b in content.items():
                (pages/(KEYS[path]+('.xhtml' if path.endswith(('.xht','.xhtml')) else '.html'))).write_bytes(b)
            base=pages.as_uri()
        digest=hashlib.sha256(opts.lilt.read_bytes()).hexdigest() if engine=='lilt' else None
        start=time.monotonic()
        cmd=['/usr/bin/python3',__file__,'--worker',engine,str(opts.lilt.resolve()),str(out),base]
        p=sp.Popen(cmd,start_new_session=True)
        monitor(p,out)
        elapsed=time.monotonic()-start
        server.shutdown()
        if p.returncode or (not opts.file and set(content)!=server.seen):
            raise RuntimeError(f'render failed or inputs missed: {len(server.seen)}/{len(content)}')
    version=(out/'version.txt').read_text() if engine=='chrome' else hashlib.sha256(opts.lilt.read_bytes()).hexdigest()
    if digest and version!=digest:
        raise RuntimeError('Lilt binary changed during capture; rebuild and rerun')
    rows=evaluate(out)
    report={'suite':SUITE,'revision':CONFIG['revision'],'engine':engine,'version_or_sha256':version,
            'jobs':jobs(engine,opts.file),'transport':'file' if opts.file else 'loopback','capture_time_s':round(elapsed,3),'result':rows}
    result=json.dumps(report,indent=2)+'\n'
    (out/'results.json').write_text(result)
    (WORK/((SUITE+'-' if SUITE!='wpt' else '')+engine+'.json')).write_text(result)
    print(engine,version,'pairs',len(rows),'matches',sum(r['status']=='MATCH' for r in rows),
          'elapsed',round(elapsed,3),'s')
    for row in rows:
        if row['status']!='MATCH':print(row['test'],row['status'],row['different_pixels'])

if __name__=='__main__':
    import sys
    if len(sys.argv)>1 and sys.argv[1]=='--worker':
        render(sys.argv[2],sys.argv[3],Path(sys.argv[4]),sys.argv[5])
    else:main()

