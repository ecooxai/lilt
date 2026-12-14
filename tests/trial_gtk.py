#!/usr/bin/python3
"""Synthetic HTTPS origins feeding two isolated Lilt GTK media sessions."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from threading import Thread
from pathlib import Path
import os,subprocess,tempfile,time
from mse import make_page
from trial_network import test_context,sri,POLICY

class Sender(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        self.server.paths.append(self.path)
        match=self.server.files.get(self.path)
        if match is None:
            self.send_error(404);return
        mime,body=match
        self.send_response(200)
        if mime=='text/html':
            self.send_header('Content-Security-Policy',POLICY+"; connect-src 'self'")
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(body)))
        self.send_header('X-Content-Type-Options','nosniff')
        self.end_headers()
        self.wfile.write(body)

def resources(folder,fmt):
    page,total=make_page(folder,fmt,action=fmt=='webm',dual=True,network=True)
    before,script=page.read_text().split('<script>')
    script,after=script.split('</script>')
    script=script.encode()
    assert len(script)<9000
    tag='<script src="/screen.js" integrity="'+sri('sha256',script)+'"></script>'
    page=(before+tag+after).encode()
    assert len(page)<1500
    files={'/'+fmt:('text/html',page),'/screen.js':('text/javascript',script)}
    for kind in ('video','audio'):
        b=(folder/(kind+'.'+fmt)).read_bytes()
        for part in range(4):
            chunk=b[part*len(b)//4:(part+1)*len(b)//4]
            assert 1<=len(chunk)<=16384
            files[f'/{kind}/{part}']=(kind+'/'+fmt,chunk)
    print('Fixture:',fmt,total,'bytes; eight requests; script bytes',len(script),flush=True)
    return files

def check():
    start=time.monotonic()
    with ExitStack() as stack:
        folder=Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='dual-trial-gui-',dir='tmp')))
        subprocess.run(['sh','media/dual/fixtures.sh',str(folder)],check=True,timeout=15)
        tls=test_context(folder.resolve())
        ports=[]
        servers=[]
        for fmt in ('mp4','webm'):
            server=stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Sender))
            server.files=resources(folder,fmt)
            server.paths=[]
            server.socket=tls.wrap_socket(server.socket,server_side=True)
            Thread(target=server.serve_forever,args=(.05,),daemon=True).start()
            stack.callback(server.shutdown)
            servers.append(server)
            ports.append(str(server.server_port))
        env={**os.environ,'no_proxy':'127.0.0.1','NO_PROXY':'127.0.0.1',
             'NO_AT_BRIDGE':'1','SDL_AUDIODRIVER':'dummy','XDG_CONFIG_HOME':str(folder.resolve())}
        p=subprocess.run(['./build/trial-gtk',*ports,str((folder/'root.pem').resolve())],
                         timeout=23,env=env,stdout=subprocess.PIPE,text=True)
        print(p.stdout,flush=True)
        for server in servers:
            print('HTTPS requests:',server.paths,flush=True)
            assert sorted(server.paths)==sorted(server.files)
        p.check_returncode()
        assert p.stdout.count('MSE state ')==13 and p.stdout.count('Visible frame ')==5
        assert p.stdout.count('TLS GUI: ')==2 and p.stdout.count('Pause acknowledged')==1
        assert 'ended:mp4:' in p.stdout and 'playing:webm:' in p.stdout
    print(f'Private HTTPS GTK: 20 requests, 16 media parts, 13 states, 5 frames, 2 origins in {time.monotonic()-start:.3f}s')

if __name__=='__main__':check()
