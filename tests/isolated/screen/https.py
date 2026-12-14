#!/usr/bin/python3
"""One isolated renderer plus a detached GTK pixel sink, two controlled TLS
origins, a fixed GET-only broker, and the exact expected application logic.
No site URL, server host, frame file, credentials, or real display arguments.
"""
from contextlib import contextmanager,ExitStack
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from threading import Event,Thread
from pathlib import Path
import time,json,subprocess,sys,os,select,struct,tempfile
import fixture
from display import (UI,CMD,GEOMETRY,VERSION,MAX,INIT,FRAME,FETCH,RESPONSE,
                     ACTION,END,DONE,TAP,HIDE,SHOW,host,surface,child,exit_ok,
                     gone,put,get,sha,iso,require,now,run_private)
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
from trial_network import test_context

GUEST=Path('build/isolated/screen/lilt-guest').resolve()
BRIDGE=GUEST.with_name('lilt-bridge')
CLEAN=Path('build/isolated/clean').resolve()
OUT=Path('tmp/screen-https').resolve()
MANIFEST=13
PALETTE={'idle':'bec6db','gold':'ffc16e','mint':'66edc1','blocked':'ef6063',
         'reset':'bd97f7','sleep':'273247'}

def origin(server):
    return 'https://127.0.0.1:'+str(server.server_port)

class Server(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        srv=self.server
        site,peer,which=srv.plan
        path=self.path
        expected=origin(site) if srv is peer else None
        ok=(self.client_address[0]=='127.0.0.1' and self.headers.get('Origin')==expected and
            self.headers.get('Host')=='127.0.0.1:'+str(srv.server_port) and
            not any(self.headers.get(k) for k in ('Cookie','Authorization','Proxy-Authorization',
                                                  'Referer','Range')))
        srv.records.append((path,ok,self.connection.version()))
        code=200
        extra={}
        html,source,csp=fixture.article(origin(peer).encode(),which=='policy')
        if srv is site and path=='/lesson':
            payload,mime=html,'text/html'
            if which=='bad-document':payload+=b' '
            extra['Content-Security-Policy']=csp.decode('ascii')
        elif srv is site and path=='/actions.js':
            payload,mime=source,'text/javascript'
            if which=='bad-controller':payload+=b'\n'
        elif srv is peer and path=='/tone':
            payload,mime=fixture.MINT if which=='mint' else fixture.GOLD,'application/json'
            if which!='no-cors':
                extra['Access-Control-Allow-Origin']=origin(peer if which=='wrong-origin' else site)
            if which=='wrong-mime':mime='text/plain'
            if which=='changed':payload=b'{"palette":"other"}'
            if which=='redirect':code=302;extra['Location']='/another'
            if which=='cancel':
                srv.waiting.set()
                if not srv.release.wait(1.5):return
        else:
            code=404;payload=b'';mime='text/plain'
        self.send_response(code)
        self.send_header('Content-Length',str(len(payload)))
        self.send_header('Content-Type',mime)
        for k,v in extra.items():self.send_header(k,v)
        self.end_headers()
        try:self.wfile.write(payload)
        except (BrokenPipeError,ConnectionResetError):pass

@contextmanager
def endpoints(handler=Server):
    with ExitStack() as stack:
        root=Path(stack.enter_context(tempfile.TemporaryDirectory(dir='tmp'))).resolve()
        tls=test_context(root)
        servers=[stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),handler)) for _ in range(2)]
        for srv in servers:
            srv.socket=tls.wrap_socket(srv.socket,server_side=True)
            srv.waiting=Event()
            srv.release=Event()
            t=Thread(target=srv.serve_forever,args=(.03,),daemon=True)
            t.start();stack.callback(t.join,1);stack.callback(srv.shutdown)
        require(servers[0].server_port!=servers[1].server_port,'origins')
        yield root,*servers

@contextmanager
def broker(root,expected):
    p=subprocess.Popen([str(BRIDGE)],env={'HOME':str(root),'LANG':'C.UTF-8',
                       'GSETTINGS_BACKEND':'memory','PATH':'/usr/bin:/bin'},
                       cwd=root,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL,start_new_session=True,close_fds=True,bufsize=0)
    try:
        os.set_blocking(p.stdin.fileno(),False)
        require(iso.executable_id(Path('/proc')/str(p.pid)/'exe')==expected,'broker image')
        yield p
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1);p.stdin.close();p.stdout.close()

def requests(site,peer,article_count,data_count):
    expected=['/lesson','/actions.js'][:article_count]
    require([p[0] for p in site.records]==expected,'site request count/order')
    require([p[0] for p in peer.records]==['/tone']*data_count,'peer request count/order')
    require(all(ok and tls in ('TLSv1.2','TLSv1.3') for path,ok,tls in site.records+peer.records),
            'credentials, origin or TLS check')

def load(s,b,site,peer,which):
    block=which=='policy'
    boot=s.rec(INIT,0,site.server_port,peer.server_port,2 if block else 1)
    put(b,boot,s.due)
    if which in ('bad-document','bad-controller'):
        exit_ok(b,5,s.due)
        requests(site,peer,1 if which=='bad-document' else 2,0)
        return None,None
    raw=fixture.article(origin(peer).encode(),block)
    expected=s.rec(MANIFEST,0,*map(len,raw),2)
    head=get(b,CMD.size,s.due)
    require(head==expected,'manifest envelope')
    packet=get(b,sum(map(len,raw)),s.due)
    require(packet==b''.join(raw),'manifest pin')
    requests(site,peer,2,0)
    return boot,head+packet

def accept(s,g,state,label=None):
    n=len(s.frames)
    header=get(g,CMD.size,s.due)
    require(header==s.rec(FRAME,n,*GEOMETRY),'isolated frame header')
    rgb=get(g,GEOMETRY[-1],s.due)
    expected=PALETTE[state]
    for y in (509,510):
        for x in (119,130,144,156):
            i=(y*800+x)*3
            require(rgb[i:i+3].hex()==expected,('state color',state,rgb[i:i+3].hex()))
    ack=s.present(header,rgb,label)
    put(g,ack,s.due)
    s.frames[-1]['state']=state

def latch(s,g,b,which,site,peer,js_step):
    n=len(s.frames)
    requests(site,peer,2,0)
    require(not select.select([g.stdout,b.stdout],[],[],.015)[0],'premature output')
    event=s.input(TAP,559,509)
    put(g,event,s.due)
    probe=get(g,CMD.size,s.due)
    require(probe==s.rec(FETCH,n,1,1,js_step,0),'scoped data request')
    # The host owns both pipes. A guest event cannot synthesize consent.
    if which=='stale-query':
        msg=list(CMD.unpack(probe));msg[1]^=1
        put(b,event+CMD.pack(*msg),s.due)
        exit_ok(b,6,s.due);exit_ok(g,6,s.due)
        requests(site,peer,2,0)
        return False
    put(b,event+probe,s.due)
    if which=='cancel':
        require(peer.waiting.wait(.4),'data request never reached server')
        exit_ok(g,6,s.due)
        peer.release.set()
    header=get(b,CMD.size,s.due)
    wanted=fixture.MINT if which=='mint' else (fixture.GOLD if which in
            ('gold','cancel','stale-response') else b'')
    require(header==s.rec(RESPONSE,n,1,1,200 if wanted else 0,len(wanted)),'data outcome')
    result=get(b,len(wanted),s.due) if wanted else b''
    require(result==wanted,'data shape')
    exit_ok(b,0,s.due)
    requests(site,peer,2,0 if which=='policy' else 1)
    if which=='cancel':return False
    if which=='stale-response':
        msg=list(CMD.unpack(header));msg[4]^=1
        put(g,CMD.pack(*msg),s.due)
        exit_ok(g,6,s.due)
        return False
    put(g,header+result,s.due)
    return True

def one(root,site,peer,which,cmd,images):
    site.plan=peer.plan=site,peer,which
    site.records=[];peer.records=[]
    live=which in ('gold','mint')
    with surface(OUT,images[UI]) as s,broker(root,images[BRIDGE]) as b:
        if which=='untrusted':
            put(b,s.rec(INIT,0,site.server_port,peer.server_port,1),s.due)
            exit_ok(b,5,s.due);requests(site,peer,0,0);s.finish(6)
            return dict(case=which,requests=[0,0],presented=0,reaped=True)
        boot,manifest=load(s,b,site,peer,which)
        if not boot:
            # Refused before any renderer can be created; a fresh blank
            # sink has received no frames and consequently rejects EOF.
            s.finish(6)
            return dict(case=which,requests=[len(site.records),0],presented=0,reaped=True)
        with child(cmd) as g:
            s.due=time.monotonic()+3.5
            require(struct.unpack('=4I',get(g,16,s.due))==(iso.READY[0],VERSION,MAX,GEOMETRY[-1]),'ready')
            pid=host.worker(g.pid,GUEST)
            host.verify(pid,GUEST,images[GUEST])
            put(g,boot+manifest,s.due)
            accept(s,g,'idle',which+'-before' if live else None)
            if live:
                put(g,s.input(TAP,406,228),s.due)
                accept(s,g,'idle')
                require(s.frames[-1]['rgb']==s.frames[0]['rgb'],'miss mutated page')
            if latch(s,g,b,which,site,peer,1):
                state=which if live else 'blocked'
                accept(s,g,state,which+'-after' if live or which=='policy' else None)
                require(s.frames[-1]['rgb']!=s.frames[0]['rgb'],'no response paint')
                steps=1
                if live:
                    visible=s.frames[-1]['rgb']
                    put(g,s.input(HIDE),s.due);accept(s,g,'sleep')
                    put(g,s.input(SHOW,check_hidden=True),s.due);accept(s,g,state)
                    require(s.frames[-1]['rgb']==visible,'resume did not restore state')
                    put(g,s.input(TAP,640,509),s.due);accept(s,g,'reset',which+'-reset')
                    steps+=3
                put(g,s.rec(END,len(s.frames)),s.due);g.stdin.close()
                require(get(g,CMD.size,s.due)==s.rec(DONE,len(s.frames),steps,1,steps+1,0),'session totals')
                exit_ok(g,0,s.due)
            else:
                require(len(s.frames)==1 and s.frames[0]['state']=='idle','a stale response was committed')
            gone(pid)
        record=s.finish()
    record.update(case=which,requests=[len(site.records),len(peer.records)],presented=len(s.frames))
    return record

def main():
    OUT.mkdir(exist_ok=True,parents=True)
    identity=lambda:{path:iso.executable_id(path) for path in (GUEST,BRIDGE,CLEAN,UI)}
    images=identity();cmd=host.invocation(GUEST)
    rows=[]
    with endpoints() as (root,a,b),tempfile.TemporaryDirectory(dir='tmp') as other:
        alternate=Path(other).resolve()
        test_context(alternate)
        for n,case in enumerate(('mint','gold','policy','no-cors','wrong-origin','wrong-mime',
                                 'redirect','changed','bad-document','bad-controller','cancel','stale-response',
                                 'stale-query','untrusted')):
            require(identity()==images,'role changed')
            print('test',case,flush=True)
            row=one(alternate if case=='untrusted' else root,*((a,b) if n%2==0 else (b,a)),case,cmd,images)
            row['direction']='A->B' if n%2==0 else 'B->A'
            rows.append(row)
            require(identity()==images,'role changed')
    require(rows[0]['frames'][0]['rgb']==rows[1]['frames'][0]['rgb'] and
            rows[0]['frames'][2]['rgb']!=rows[1]['frames'][2]['rgb'],'presentation not data driven')
    result=dict(utc=now(),cases=rows,images={k.name:v for k,v in images.items()},
                scope='One synthetic app. A/B are distinct TLS loopback ports under an ephemeral CA. One linked script, one GET slot, no public ingress, audio or media. Neither guest nor pixel viewer has network access.')
    (OUT/'report.json').write_text(json.dumps(result,indent=2)+'\n')
    print('PASS',len(rows),'TLS cases,',sum(r['presented'] for r in rows),'visible acks,',
          sum(sum(r['requests']) for r in rows),'verified requests, all reaped')

if __name__=='__main__':run_private(__file__,main)
