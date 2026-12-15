#!/usr/bin/python3
"""Compare two Lilt engines on private HTTPS documents and exact request logs.

The C network-test loader is not the narrower transcript scanner and not the
ordinary preview. No external origin can be chosen by this driver. Neither
test CA nor cookies, service worker state, profile or device grants persist.
"""
from contextlib import ExitStack
from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import hashlib,json,os,ssl,subprocess,sys,tempfile,time
from trial_network import test_context,sri,POLICY

PROVIDER=b'window.LiltLibrary=function Book(){};document.title="provider";'
READER=b'''(()=>{
  const k=["Lilt","Library"].join(""), r=window[k];
  if(r.prototype)document.title="ready";
})();'''
CLASSIC="text/javascript; charset=utf-8"
SCRIPT='<script src="/provider"></script>'
INTEGRITY=sri('sha384',PROVIDER)
BLOCK="default-src 'none'; script-src 'none'"
def require(ok,why):
    if not ok:raise RuntimeError(why)
@dataclass(frozen=True)
class Case:
    label:str
    html:bytes
    csp:str
    log:tuple
    result:tuple  # admitted programs, script errors, numeric DOM marker

def cases(other):
    rows=[]
    def add(label,src='/provider',*,markup=None,attrs='',csp=POLICY,log=None,expect=(1,0,1)):
        if markup is None:markup=f'<script src="{src}"{attrs}></script>'
        doc='<!doctype html><html><head><title>untouched</title></head><body>'+markup+'</body></html>'
        rows.append(Case(label,doc.encode(),csp,(src,) if log is None else tuple(log),expect))
    def deny(label,src='/provider',**opts):add(label,src,expect=(0,0,0),**opts)
    def absent(label,**opts):deny(label,log=(),**opts)
    add('extensionless text/javascript')
    add('extensionless application/javascript','/application')
    add('extensionless typed classic',attrs=' type="text/javascript"')
    add('extensionless integrity',attrs=f' integrity="{INTEGRITY}"')
    add('extensionless relative','../provider',log=['/provider'])
    add('extensionless with query','/provider?revision=2')
    add('extensionless with fragment','/provider#stage',log=['/provider'])
    add('extensionless normalized path','/media/../provider',log=['/provider'])
    add('classic with mjs suffix','/provider.mjs')
    add('same-origin redirect with integrity','/moved',log=['/moved','/provider'],attrs=f' integrity="{INTEGRITY}"')
    add('exact 4095 bytes + terminator','/fits')
    deny('missing room for terminator','/full')
    deny('over byte allowance','/large')
    deny('integrity mismatch',attrs=f' integrity="{sri("sha384",READER)}"')
    deny('changed after redirect','/stale',log=['/stale','/changed'],attrs=f' integrity="{INTEGRITY}"')
    deny('denied cross-origin redirect','/other')
    deny('denied redirect to http','/plain')
    deny('redirect limit','/loop',log=['/loop']*6)
    deny('wrong MIME after redirect','/not-script',log=['/not-script','/html'])
    deny('status not OK','/notfound')
    deny('HTML response','/html')
    deny('actual HTML document','/page-body')
    deny('JSON response','/json')
    deny('plain text response','/text')
    deny('missing Content-Type','/missing')
    deny('wrong MIME even on js suffix','/bad.js')
    absent('script type does not request classic',markup='<script type="application/json" src="/provider"></script>')
    absent('ordinary link is not a script',markup='<a href="/provider">More</a>')
    absent('inert template',markup='<template>'+SCRIPT+'</template>')
    absent('nomodule skipped',attrs=' nomodule')
    absent('policy denies self',csp=BLOCK)
    absent('no policy in strict loader',csp='')
    absent('script-src-elem denies script',csp=POLICY+"; script-src-elem 'none'")
    absent('meta narrows policy',markup='<meta http-equiv="Content-Security-Policy" content="'+BLOCK+'">'+SCRIPT)
    absent('cross origin direct',src=other+'/unused')
    reader='<script src="/consumer"></script>'
    add('provider available before read',markup=SCRIPT+reader,log=['/provider','/consumer'],expect=(2,0,2))
    add('provider only available later',markup=reader+SCRIPT,log=['/consumer','/provider'],expect=(2,1,1))
    add('deferred provider runs too late',markup=SCRIPT.replace(' src',' defer src')+reader,
        log=['/provider','/consumer'],expect=(2,1,1))
    add('deferred pair in source order',markup=(SCRIPT+reader).replace(' src',' defer src'),
        log=['/provider','/consumer'],expect=(2,0,2))
    require(len(rows)<=48 and len(rows)==len({x.label for x in rows}),'fixture inventory')
    return rows
class Local(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        s=self.server
        name=self.path
        s.seen.append(name)
        if any(h in self.headers for h in ('Authorization','Cookie','Proxy-Authorization')):
            s.unexpected=True
        code,body,mime,csp,where=200,PROVIDER,CLASSIC,'',None
        redirects={'/moved':'/provider','/stale':'/changed','/other':s.other+'/unused','/loop':'/loop',
            '/plain':f'http://127.0.0.1:{s.server_port}/unused','/not-script':'/html'}
        if s.is_peer:s.unexpected=True;code=404;body=b''
        elif name.startswith('/page/'):
            item=s.cases[int(name[6:])]
            body,mime,csp=item.html,'text/html; charset=utf-8',item.csp
        elif name in ('/provider','/provider?revision=2','/provider.mjs'):pass
        elif name=='/application':mime='application/javascript'
        elif name=='/consumer':body=READER
        elif name in ('/fits','/full','/large'):
            body=PROVIDER.ljust({'/fits':4095,'/full':4096,'/large':4097}[name])
        elif name=='/changed':body=PROVIDER+b' '
        elif name in redirects:code,body,where=302,b'',redirects[name]
        elif name=='/notfound':code=404
        elif name=='/page-body':body=b'<!doctype html><title>Response</title>';mime='text/html'
        elif name in ('/html','/json','/text','/missing','/bad.js'):
            # Still valid JS source: refusal must not be a parser accident.
            mime={'/html':'text/html','/json':'application/json','/text':'text/plain',
                  '/bad.js':'text/html','/missing':None}[name]
        else:code=404;body=b'';s.unexpected=True
        self.send_response(code)
        if mime:self.send_header('Content-Type',mime)
        if csp:self.send_header('Content-Security-Policy',csp)
        if where:self.send_header('Location',where)
        self.send_header('X-Content-Type-Options','nosniff')
        self.send_header('Content-Length',str(len(body)))
        self.send_header('Cache-Control','no-store')
        try:
            self.end_headers()
            self.wfile.write(body)
        except (ssl.SSLEOFError,ConnectionResetError,BrokenPipeError):
            if name!='/large':s.unexpected=True

def digest(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda:f.read(131072),b''):h.update(chunk)
    return h.hexdigest()
def run(driver,worker,*,handler=Local,pages=cases,record=None):
    started=time.monotonic()
    with ExitStack() as stack:
        work=Path(stack.enter_context(tempfile.TemporaryDirectory(dir='tmp'))).resolve()
        tls=test_context(work)
        a,b=[stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),handler)) for _ in range(2)]
        for src,peer in ((a,b),(b,a)):
            src.socket=tls.wrap_socket(src.socket,server_side=True)
            src.is_peer=src is b;src.seen=[];src.unexpected=False
            src.other=f'https://127.0.0.1:{peer.server_port}'
            src.cases=pages(src.other)
            t=Thread(target=src.serve_forever,args=(.05,),daemon=True);t.start()
            stack.callback(t.join,1);stack.callback(src.shutdown)
        root=work/'bin';root.mkdir()
        pins={}
        for name in (driver,worker,'lilt-raster','lilt-markup'):
            src=Path('build')/name
            require(src.is_file() and not src.is_symlink(),name)
            dst=root/('lilt-js-trial' if name==worker else name)
            os.link(src,dst)
            require(dst.samefile(src),name)
            pins[name]=digest(dst)
        env=dict(HOME=str(work),XDG_CONFIG_HOME=str(work/'profile'),NO_AT_BRIDGE='1',PATH='/usr/bin:/bin',
                 LANG='C.UTF-8',NO_PROXY='127.0.0.1',no_proxy='127.0.0.1',SDL_AUDIODRIVER='dummy')
        task=subprocess.run([root/driver,str(a.server_port),str(len(a.cases)),work/'root.pem'],
            cwd=work,env=env,capture_output=True,text=True,timeout=18)
        require(task.returncode==0,(worker,task.returncode,len(a.seen),task.stderr[-360:]))
        expected=[];rows=[];lines=task.stdout.splitlines()
        require(len(lines)==len(a.cases),('missing case',len(lines)))
        for i,(item,line) in enumerate(zip(a.cases,lines)):
            expect=[f'/page/{i}',*item.log];expected.extend(expect)
            fields=line.split();require(fields[:2]==['case',str(i)],(item.label,fields))
            decoded=tuple(int(x) for x in fields[2:])
            require(decoded==item.result,(item.label,decoded,item.result))
            if record is not None:
                rows.append(record(item,decoded));continue
            rows.append(dict(label=item.label,admitted=decoded[0],errors=decoded[1],
                             marker=['untouched','provider','ready'][decoded[2]],asset_requests=len(item.log)))
        require(not a.unexpected and not b.unexpected and not b.seen,'unexpected peer or credentials')
        require(a.seen==expected,('dispatch discrepancy',len(a.seen),len(expected),
                next(((x,y) for x,y in zip(a.seen,expected) if x!=y),None)))
        require(all(pins[k]==digest(Path('build')/k) for k in pins),'changed binary')
        print('PASS',worker,len(rows),'cases;',len(a.seen),'HTTPS requests, 0 peer requests',flush=True)
        return dict(pins=pins,cases=rows,requests=len(a.seen),peer_requests=0,
                    wall=round(time.monotonic()-started,4))
def main():
    require(len(sys.argv)==1,'no external arguments')
    report={name:run('trial-suffix',name) for name in ('lilt-js-trial','lilt-js-v8-trial')}
    require(len({json.dumps(v['cases']) for v in report.values()})==1,'engine comparison')
    Path('tmp/suffix-report.json').write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
