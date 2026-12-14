#!/usr/bin/python3
"""Local, no-script project comparison of public CLI and headless Chrome CSP."""
import argparse, concurrent.futures, hashlib, http.server, json, os, subprocess, sys, tempfile, threading
from collections import Counter
from pathlib import Path
from PIL import Image, ImageColor
from fixtures import COLORS, SHEET, png, fixtures

HERE=Path(__file__).resolve().parent
ROOT=HERE.parent.parent
WORK=HERE/'.work'
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def sources(rows):
    result={}
    image=png()
    for row in rows:
        name='/'+row['name']+'/'
        result[name+'index.html']=('text/html; charset=utf-8',row['html'].encode(),row['headers'])
        result[name+'sheet.css']=('text/css',SHEET.encode(),[])
        result[name+'marker.png']=('image/png',image,[])
    return result

def observe(out,kind,exe,quick):
    browser=kind.split('-')[0]
    offline=kind.endswith('-meta')
    rows=fixtures()
    if quick:rows=rows[:2]
    if offline:
        import html
        for row in rows:
            meta=''.join('<meta http-equiv="Content-Security-Policy" content="'+html.escape(value,quote=False)+'">' for value in row['headers'])
            row['html']=row['html'].replace('<link rel="stylesheet" href="sheet.css">',meta).replace('<img width="72" height="40" alt="" src="marker.png">','')
            row['expected']='0'+row['expected'][1:3]+'0'
            row['headers']=[]
            (out/(row['name']+'.html')).write_text(row['html'])
        if not quick:
            for name,record in json.loads((HERE/'pinned.json').read_text())['sources'].items():
                snippet=('<!doctype html><html><head><meta charset="utf-8"><title>policy-'+name+'</title>'+
                         record['meta']+record['style']+'</head>'+record['body']+
                         '<p class="target">POLICY MODE</p></body></html>')
                if '<script' in snippet or 'src=' in snippet:raise ValueError('non-static marker')
                (out/(name+'.html')).write_text(snippet)
                rows.append(dict(name=name,expected='0000',blue=record['blue']))
    files={} if offline else sources(rows)
    requests=Counter()
    class Server(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            requests[self.path]+=1
            if self.path not in files:
                self.send_response(404)
                self.end_headers()
                return
            mime,data,headers=files[self.path]
            self.send_response(200)
            self.send_header("Content-Type",mime)
            self.send_header("Cache-Control","no-store")
            for value in headers:self.send_header("Content-Security-Policy",value)
            self.send_header("Content-Length",str(len(data)))
            self.end_headers()
            self.wfile.write(data)
    env={k:v for k,v in os.environ.items() if k not in ('DISPLAY','WAYLAND_DISPLAY')}
    env.update(NO_PROXY='127.0.0.1', no_proxy='127.0.0.1')
    def one(row):
        name=row['name']
        stem=kind+'-'+name
        url=origin+'/'+name+'/index.html'
        if offline:url=(out/(name+'.html')).as_uri()
        pngfile=out/(stem+'.png')
        with tempfile.TemporaryDirectory(dir=out,ignore_cleanup_errors=True) as profile:
            if browser=='chrome':
                args=[exe,'--headless','--no-first-run','--disable-default-apps','--disable-background-networking',
                      '--disable-sync','--disable-extensions','--disable-gpu','--no-default-browser-check',
                      '--user-data-dir='+profile,'--window-size=800,600','--screenshot='+str(pngfile),url]
            else:
                args=[exe,'--cpu','--dump','--width','800','--height','600','--screenshot',str(pngfile),url]
            proc=subprocess.run(args,env=env,capture_output=True,text=True,timeout=12)
        (out/(stem+'.log')).write_text(proc.stdout+'\n'+proc.stderr)
        if proc.returncode!=0 or not pngfile.exists():
            raise RuntimeError('capture failed: '+stem)
        if browser=='lilt' and ('status=200 ' not in proc.stdout or 'title="policy-'+name+'"' not in proc.stdout or 'scripts=0 ' not in proc.stdout):
            raise RuntimeError('invalid local capture: '+stem)
        with Image.open(pngfile) as image:
            if image.size!=(800,600):raise RuntimeError('unexpected viewport')
            rgb=image.convert('RGB')
            colors=Counter(rgb.getdata())
        pixels=[colors[ImageColor.getrgb(v)] for v in COLORS.values()]
        ink=sum(v for k,v in colors.items() if max(k)<96)
        bits=''.join('1' if n==72*40 else '0' if n==0 else '?' for n in pixels)
        result=dict(name=name,expected=row['expected'],bits=bits,pixels=pixels,ink=ink)
        if 'blue' in row:
            result.update(expect_blue=row['blue'],blue_pixels=colors[(0,0,255)])
        return result
    version=subprocess.check_output([exe,'--version'],env=env,text=True).strip()
    with http.server.ThreadingHTTPServer(('127.0.0.1',0),Server) as srv:
        origin='http://127.0.0.1:'+str(srv.server_port)
        thread=threading.Thread(target=srv.serve_forever,daemon=True)
        thread.start()
        try:
            with concurrent.futures.ThreadPoolExecutor(2 if browser=='chrome' else 4) as pool:
                results=list(pool.map(one,rows))
        finally:
            srv.shutdown()
            thread.join()
    for row in results:
        row['gets']=[requests['/'+row['name']+'/'+part] for part in ('index.html','sheet.css','marker.png')]
        bits=row['expected']
        row['pass']=(row['bits']==bits and row['ink']>25 and row['gets']==[int(not offline),int(bits[0]),int(bits[3])])
        if 'expect_blue' in row:
            row['pass'] &= (row['blue_pixels']>1000 if row['expect_blue'] else row['blue_pixels']==0)
    (out/(kind+'.json')).write_text(json.dumps(dict(version=version,results=results,
        requests=requests,passed=sum(r['pass'] for r in results)),indent=2))

def monitor(out,kind,*args):
    name='policy-'+out.name+'-'+kind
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
    p.add_argument('--smoke',action='store_true')
    p.add_argument('--chrome-http',action='store_true',help='optional only if top-level Chrome loopback works')
    a=p.parse_args()
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK))
    print(out,flush=True)
    binary=a.binary.resolve()
    def identity():return {b.name:digest(b) for b in (binary,HERE/'fixtures.py',HERE/'run.py',HERE/'pinned.json')}
    before=identity()
    results={}
    chrome=os.getenv('CHROME','google-chrome')
    batches=[('lilt-http',binary),('lilt-meta',binary),('chrome-meta',chrome)]
    if a.chrome_http:batches.append(('chrome-http',chrome))
    for kind,exe in batches:
        stats=monitor(out,kind,sys.executable,__file__,'--capture',str(out),kind,str(exe),str(int(a.smoke)))
        res=json.loads((out/(kind+'.json')).read_text())
        res['resources']=stats
        results[kind]=res
        print(kind,res['passed'],'of',len(res['results']),flush=True)
        print([r for r in res['results'] if not r['pass']],flush=True)
    if before!=identity():raise RuntimeError('Changed identity')
    (out/'report.json').write_text(json.dumps(dict(sha256=before,smoke=a.smoke,
        order=list(COLORS),engines=results),indent=2)+'\n')

if __name__=='__main__':
    if len(sys.argv)==6 and sys.argv[1]=='--capture':
        observe(Path(sys.argv[2]),sys.argv[3],sys.argv[4],bool(int(sys.argv[5])))
    else:main()
