#!/usr/bin/python3
"""Private local ES module smoke comparison. Custom diagnostics, not WPT."""
import argparse, concurrent.futures, hashlib, http.server, json, re, subprocess, sys, tempfile, threading
from collections import Counter
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import worker_identity
from fixtures import CASES

HERE=Path(__file__).resolve().parent
ROOT=HERE.parent.parent
WORK=HERE/'.work'

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def prepare(out):
    hashes={}
    for row in CASES:
        folder=out/'pages'/row['name']
        for name,source in row['sources'].items():
            target=folder/name
            target.parent.mkdir(parents=True,exist_ok=True)
            target.write_text(source)
            hashes[row['name']+'/'+name]=digest(target)
    (out/'pages.json').write_text(json.dumps({r['name']:r['name']+'/index.html' for r in CASES}))
    return hashes

def chrome(out):
    # Chrome enforces CORS for file module graphs. Serve only the JS map
    # on loopback, and set a base URL for the dedicated file entry page.
    files={'/'+r['name']+'/'+key:source.encode() for r in CASES for key,source in r['sources'].items() if key.endswith('js')}
    class Page(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            data=files.get(self.path)
            if data is None:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header('Access-Control-Allow-Origin','*')
            self.send_header('Content-Type','text/javascript; charset=utf-8')
            self.send_header('Content-Length',str(len(data)))
            self.end_headers()
            self.wfile.write(data)
    driver=(HERE.parent/'wpt-dom/chrome.mjs').read_text()
    if driver.count("'document.title'")!=1:raise ValueError('collector changed')
    driver=driver.replace("'document.title'","'new Promise(done=>setTimeout(()=>done(document.title),60))'")
    (out/'trace.mjs').write_text(driver)
    with http.server.ThreadingHTTPServer(('127.0.0.1',0),Page) as srv:
        origin='http://127.0.0.1:'+str(srv.server_port)
        for r in CASES:
            folder=out/'chrome-html'/r['name']
            folder.mkdir(parents=True,exist_ok=True)
            source=r['sources']['index.html']
            (folder/'index.html').write_text(source.replace('<meta charset="utf-8">','<meta charset="utf-8"><base href="'+origin+'/'+r['name']+'/index.html">'))
        thread=threading.Thread(target=srv.serve_forever,daemon=True)
        thread.start()
        try:
            subprocess.run(['node',str(out/'trace.mjs'),(out/'chrome-html').as_uri(),str(out/'pages.json'),str(out)],check=True,timeout=80)
        finally:
            srv.shutdown()
            thread.join()

def lilt(out,binary,jobs):
    def single(row,enable=True):
        name=row['name']
        prefix=name if enable else 'disabled'
        html=out/'pages'/name/'index.html'
        args=[str(binary), '--dump','--screenshot',str(out/(prefix+'.png')),str(html)]
        if enable:args.insert(1,'--enable-local-scripts')
        try:
            r=subprocess.run(args,capture_output=True,text=True,timeout=6)
        except subprocess.TimeoutExpired:
            return dict(title=None,scripts=None,exit='timeout')
        (out/(prefix+'.txt')).write_text(r.stdout+'\n'+r.stderr)
        title=re.search(r'\btitle="([^"]*)"',r.stdout)
        scripts=re.search(r'\bscripts=(-?\d+)',r.stdout)
        return dict(title=title[1] if title else None,scripts=int(scripts[1]) if scripts else None,exit=r.returncode)
    disabled=single(next(r for r in CASES if r['name']=='entry-strict'),False)
    if disabled['title']!='WAIT' or disabled['exit']!=0 or disabled['scripts'] not in (0,None):
        raise ValueError(('unexpected disabled state',disabled))
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        rows=list(pool.map(single,CASES))
    (out/'lilt.json').write_text(json.dumps(dict(disabled=disabled,rows=rows)))

def monitor(out,kind,*args):
    name='modules-'+out.name+'-'+kind
    subprocess.run([sys.executable,'tests/monitor.py',name,*args],cwd=ROOT,check=True)
    record=json.loads((ROOT/'tmp'/(name+'.json')).read_text())
    if record['flags'] or not record['samples'] or record['exit_code']!=0:
        raise RuntimeError('monitor check failed: '+name)
    stats={k:record[k] for k in ('wall_seconds','child_cpu_s','max_individual_RSS_native',
        'peak_sampled_PSS_MiB','child_block_writes_MiB','artifacts_delta_MiB','flags')}
    stats.update(disk_MiB=[record[k]['disk_free_MiB'] for k in ('baseline','final')],samples=len(record['samples']))
    return stats


def main():
    p=argparse.ArgumentParser()
    p.add_argument('--binary',type=Path,default=ROOT/'build/lilt')
    p.add_argument('--jobs',type=int,default=6,choices=range(4,9))
    a=p.parse_args()
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK));print(out,flush=True)
    binary=a.binary.resolve()
    def identity():
        return worker_identity.checksums(binary,HERE/'fixtures.py')
    before=identity()
    files=prepare(out)
    stats={'lilt':monitor(out,'lilt',sys.executable,__file__,'--lilt',str(out),str(binary),str(a.jobs)),
           'chrome':monitor(out,'chrome',sys.executable,__file__,'--chrome',str(out))}
    if before!=identity() or any(digest(out/'pages'/key)!=val for key,val in files.items()):
        raise ValueError('input changed')
    l=json.loads((out/'lilt.json').read_text())
    results=[]
    for row,record in zip(CASES,l['rows'],strict=True):
        name=row['name']
        reference=json.loads((out/(name+'.json')).read_text())
        good=reference==row['expected']
        valid=record['exit']==0 and (record['scripts'] or 0)>0
        result='error' if not valid else ('match' if record['title']==row['expected'] else 'different')
        if not good:result='reference-mismatch'
        results.append(dict(name=name,group=row['group'],expected=row['expected'],chrome=reference,lilt=record,status=result))
    controls=[x for x in results if x['group']=='control']
    tests=[x for x in results if x['group']!='control']
    if any(r['status']!='match' for r in controls):raise ValueError(('bad controls',controls))
    report=dict(kind='project-owned examples, NOT WPT',js_worker=worker_identity.selected(binary).name,sha256=before,chrome=(out/'version.txt').read_text(),
                resources=stats,jobs=a.jobs,disabled=l['disabled'],controls=controls,total=len(tests),
                chrome_matched=sum(t['chrome']==t['expected'] for t in tests),
                counts=dict(Counter(t['status'] for t in tests)),tests=tests)
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(report['total'],report['chrome_matched'],report['counts'])

if __name__=='__main__':
    if len(sys.argv)==3 and sys.argv[1]=='--chrome':chrome(Path(sys.argv[2]))
    elif len(sys.argv)==5 and sys.argv[1]=='--lilt':lilt(Path(sys.argv[2]),Path(sys.argv[3]),int(sys.argv[4]))
    else:main()
