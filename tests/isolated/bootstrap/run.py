#!/usr/bin/python3
"""Fresh private HTTPS document → separate no-VM review → one script →
two immutable responses handed to a pinned, disconnected QuickJS guest."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import hashlib,json,os,struct,subprocess,sys,tempfile,time
from fixtures import OUT,CONTROLLER,MODES,NONCE,POLICIES,page

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'fields'))
import host
from host import require,worker,verify,iso,pair,U
from verify import TYPE,TARGET,exact,test_context
PLAYER=(OUT/'player').resolve()
UNIT=(OUT/'asset').resolve()
JS='text/javascript; charset=utf-8'
CASES=('normal','list','silent','hidden','detached','deny','deny list','wrong nonce',
       'report only','bad mime','redirect','bad integrity','wrong lease','cancel')
KEYS=('status','slots','packed','attempted','faults','initial','attached','paint','control',
      'clicks','ack','changed')
def response(case):
    body=page(case if case in MODES else 'normal')
    headers=POLICIES
    if case=='wrong nonce':
        body=body.replace(b'id="boot" nonce="'+NONCE.encode()+b'"',b'id="boot" nonce="Tm8="')
    if case in ('deny','deny list'):
        headers=(POLICIES[0],POLICIES[1].replace(NONCE,'T3RoZXI='),POLICIES[2])
    if case in ('list','deny list'):headers=(', '.join(headers),)
    if case=='report only':headers=()
    return body,headers

class Server(BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*args):pass
    def do_GET(self):
        s=self.server
        s.log.append(self.path)
        asset=self.path=='/controller.js'
        if (self.path not in (TARGET,'/controller.js') or
            self.headers.get('Accept-Encoding')!='identity' or
            self.headers.get('Host')!=f'127.0.0.1:{s.server_port}' or
            self.headers.get('Accept')!=('text/javascript' if asset else 'text/html') or
            any(k in self.headers for k in ('Cookie','Authorization','Proxy-Authorization','Referer','Range'))):
            s.bad=True;self.send_error(400);return
        if not asset:
            body,headers=response(s.case)
            self.send_response(200)
            self.send_header('Content-Type',TYPE)
            for value in headers:self.send_header('Content-Security-Policy',value)
            # This cannot be used to deny an authorized script or to supply a missing grant.
            self.send_header('Content-Security-Policy-Report-Only',"script-src 'none'")
        else:
            body=CONTROLLER+(b' ' if s.case=='bad integrity' else b'')
            self.send_response(302 if s.case=='redirect' else 200)
            if s.case=='redirect':self.send_header('Location','/unused.js')
            self.send_header('Content-Type',TYPE if s.case=='bad mime' else JS)
        self.send_header('Content-Length',str(len(body)))
        self.send_header('Connection','close')
        self.end_headers()
        self.wfile.write(body)

def images():
    return {**host.identities(),PLAYER.name:iso.executable_id(PLAYER),UNIT.name:iso.executable_id(UNIT)}

def get_controller(port,work,pins,lease,due,case):
    require(images()==pins and pair.remainder(due)>2.4,'asset lease')
    env=dict(HOME=str(work),XDG_CONFIG_HOME=str(work/'empty'),PATH='/usr/bin:/bin',LANG='C.UTF-8',
             NO_AT_BRIDGE='1')
    p=subprocess.Popen([UNIT,str(port),work/'root.pem'],cwd=work,env=env,close_fds=True,
            stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    try:
        image=Path(f'/proc/{p.pid}/exe')
        require(os.path.samefile(image,UNIT) and iso.executable_id(image)==pins[UNIT.name],'asset image')
        pair.same_pipe(p.pid,p)
        pair.send(p,lease,due);p.stdin.close()
        data=bytes(iso.take(p,host.CAP+1,due/1e9))
        code=p.wait(timeout=pair.remainder(due))
        require(not pair.present(p.pid) and images()==pins,'asset teardown')
        if case in ('redirect','bad mime'):
            require(code==(6 if case=='redirect' else 8) and not data,'asset decline')
            return None
        require(not code and 168<len(data)<=host.CAP and data[:24]==lease,'asset envelope')
        url=f'https://127.0.0.1:{port}/controller.js'.encode()
        body=CONTROLLER+(b' ' if case=='bad integrity' else b'')
        length=str(len(body)).encode()
        require(data[24:136]==U(0x4c464131,len(data),11,200,port,len(url),len(JS),len(length),
                               0,len(body),*([0]*18)),'asset dimensions')
        require(data[136:-32]==url+JS.encode()+length+body and
                hashlib.sha256(data[:-32]).digest()==data[-32:],'asset receipt')
        return data
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1);p.stdin.close();p.stdout.close()

def session(case,packet,script,pins,lease,due,cmd):
    require(type(packet)==type(script)==bytes and images()==pins and
            pair.remainder(due)>2.4,'immutable handoff')
    stop=min(due,time.monotonic_ns()+2_400_000_000)
    p=subprocess.Popen(cmd,cwd='/',env={},close_fds=True,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL,bufsize=0)
    pids=[]
    try:
        require(iso.take(p,16,stop/1e9)==U(0x42535431,4<<20,host.CAP,48),'entry handshake')
        pid=worker(p.pid,PLAYER);pids=pair.hierarchy(pid,p.pid)
        verify(pid,PLAYER,pins[PLAYER.name]);pair.same_pipe(pid,p)
        if case=='wrong lease':
            # Keep a correct unkeyed digest while changing only the actor identity.
            changed=script[:8]+bytes([script[8]^1])+script[9:-32]
            script=changed+hashlib.sha256(changed).digest()
        pair.send(p,struct.pack('<Q',stop)+lease+U(len(packet),len(script))+packet,stop)
        if case!='cancel':pair.send(p,script,stop)
        p.stdin.close()
        raw=iso.take(p,49,stop/1e9)
        code=p.wait(timeout=pair.remainder(stop))
        require(pair.reaped(pids,stop) and images()==pins,'script process teardown')
        pair.remainder(stop)
        if case=='cancel':
            require(code==5 and not raw,'partial handoff reached execution');return {}
        require(code==0 and len(raw)==48,('guest exit',code,len(raw)))
        out=dict(zip(KEYS,struct.unpack('<12I',raw),strict=True))
        return out
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        if pids:require(pair.reaped(pids,max(stop,time.monotonic_ns()+350_000_000)),'orphan')
        p.stdin.close();p.stdout.close()

def run(case,s,work,pins,ordinary,cmd):
    s.case=case;s.log=[]
    port=s.server_port
    due,lease=host.issue()
    p={k:pins[k] for k in host.identities()}
    code,doc=host.receive(port,work/'root.pem',work,p,due,lease)
    row=dict(case=case,requests=1,inspected=False,guest=False,attempted=0,clicks=0,ack=0)
    if case=='report only':
        require(code==8 and doc is None,'no enforcing fields');row['stage']='no grant';return row
    require(code==0,('document receipt',case,code))
    exact(doc,*response(case),port,False)
    inv=host.inspect(doc,port,p,ordinary,due,lease)
    row.update(inspected=True,fields=inv['fields'],layers=inv['layers'])
    require((row['fields'],row['layers'])==((1 if 'list' in case else 3),3),('profile',case,inv))
    if case in ('wrong nonce','deny','deny list'):
        require(inv['status']=='unsupported policy' and
                inv['first_slot']==(3 if case=='wrong nonce' else 1),('must withhold',case,inv))
        row.update(stage='policy denied',first_slot=inv['first_slot']);return row
    require(inv['status']=='reviewed' and (inv['inline'],inv['external'],inv['state'],inv['slots'],
            inv['required'],inv['js_path_shape'])==(2,1,1,4,3,1),('full original plan',inv))
    # A grant is finite: the original receive bytes above match an authored
    # document and original fields. No path comes from either child.
    row['requests']=2
    asset=get_controller(port,work,pins,lease,due,case)
    if asset is None:
        row['stage']='transport denied';return row
    out=session(case,doc,asset,pins,lease,due,cmd)
    row.update(guest=True,**out)
    if case=='cancel':
        row['stage']='cancelled before script';return row
    if case in ('bad integrity','wrong lease'):
        require(out['status']==(4 if case=='bad integrity' else 1) and
                not any(out[k] for k in KEYS[3:]),('must reject before execution',case,out))
        row['stage']='sealed rejection';return row
    shown=case!='detached';control=shown and case!='hidden';ack=control and case!='silent'
    expected=(0,4,inv['known_bytes']+len(CONTROLLER)+1,3,0,1,int(shown),int(shown),
              int(control),int(control),int(ack),112*28 if ack else 0)
    require(tuple(out.values())==expected,(case,out,expected))
    row['stage']='control acknowledged' if ack else 'negative lifecycle'
    return row

def main():
    require(len(sys.argv)==1 and host.COLLECT.name=='collect' and host.INSPECT.name=='inspect','private only')
    _,ordinary=host.setup()
    cmd=host.invocation(PLAYER)
    pins=images()
    symbols=subprocess.check_output(['/usr/bin/nm',str(PLAYER)],timeout=3)
    require(b' JS_Eval' in symbols and b' tt_compile' in symbols and b' field_at' in symbols and
            not any(t in symbols for t in (b'v8_',b'soup_',b'g_socket_',b'g_spawn_',b'gtk_window_',
                                          b'avcodec_',b'mse_start',b'g_file_get_contents')),'guest authority')
    symbols=subprocess.check_output(['/usr/bin/nm',str(UNIT)],timeout=3)
    require(b'soup_session_send' in symbols and b' JS_' not in symbols and
            b'parse_mode' not in symbols,'transport authority')
    rows=[]
    with ExitStack() as stack:
        work=Path(stack.enter_context(tempfile.TemporaryDirectory(dir='tmp'))).resolve()
        context=test_context(work)
        s=stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Server))
        s.socket=context.wrap_socket(s.socket,server_side=True)
        s.bad=False
        t=Thread(target=s.serve_forever,daemon=True);t.start()
        stack.callback(t.join,2);stack.callback(s.shutdown)
        for case in CASES:
            row=run(case,s,work,pins,ordinary,cmd)
            require(not s.bad and s.log==[TARGET,'/controller.js'][:row['requests']] and images()==pins,'scope')
            rows.append(row)
            print(case,row['stage'],flush=True)
    require(rows[0]['changed']==rows[1]['changed']==3136 and
            rows[5]['first_slot']==rows[6]['first_slot']==1,'policy equivalence')
    totals={k:sum(int(r[k]) for r in rows) for k in ['requests','inspected','guest','attempted','clicks','ack']}
    require(list(totals.values())==[24,13,8,15,3,2],totals)
    data=dict(scope='Authored private HTTPS only. Offscreen, script-created video placeholder and request control. No media/decoded frame, public site evidence or permission.',binaries=pins,
              tests=len(rows),totals=totals,rows=rows)
    (OUT/'report.json').write_text(json.dumps(data,indent=2)+'\n')
    print('PASS',len(rows),totals)
if __name__=='__main__':main()
