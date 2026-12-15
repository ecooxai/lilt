"""Private content for the transaction test; never used by the issuer."""
from pathlib import Path
import base64,hashlib,os
from http.server import BaseHTTPRequestHandler
from threading import Thread
from contextlib import contextmanager
from http.server import ThreadingHTTPServer
from verify import test_context

CONTROLLER=(Path(__file__).resolve().parent.parent/'bootstrap'/'controller.js').read_text()

def integrity(body):
    return 'sha256-'+base64.b64encode(hashlib.sha256(body).digest()).decode('ascii')

def generate(case):
    # The server's ephemeral policy, JavaScript bytes, URL and DOM change on
    # each transaction, independently of the host and executable identities.
    nonce=os.urandom(12).hex()
    route='/packs/'+os.urandom(8).hex()+'-'
    proof=os.urandom(8).hex()
    attrs=' nonce="'+nonce+'"'
    path=lambda n:route+str(n)+'.js'
    blocked='Tm8=' if case=='different rule' else nonce
    layers=["script-src 'nonce-"+nonce+"' 'strict-dynamic'; object-src 'none'",
            "script-src 'self' 'nonce-"+blocked+"'; connect-src 'none'",
            "require-trusted-types-for 'script'; trusted-types notice"]
    if case=='grouped':layers=[', '.join(layers)]
    if case=='directive':layers.append("sandbox")
    intro='<script id="intro"'+attrs+'>window.stage="'+proof+'";</script>'
    inline='silent' if case=='silent' else 'normal'
    model='<script id="model" type="application/json">{"mode":"'+inline+'"}</script>'
    provider=('if (window.stage !== "'+proof+'" || document.currentScript.id !== "provider") throw Error();'
              'window.phase=1;').encode()
    controller=('if(window.stage!=="'+proof+'")throw Error();\n'+CONTROLLER).encode()
    if case=='deferred failure':controller=b'throw new TypeError();\n'+controller
    if case=='scaled':
        controller=b'if (window.extra!==5 || window.ticks!==40) throw Error();\n'+controller
    units={path(1):controller,path(2):provider}
    def unit(index,name,phase=''):
        src=path(index)
        if case=='wrong path' and index==2:src='https://other.invalid/never.js'
        sri=integrity(units[path(index)])
        tag=('<script id="'+name+'"'+attrs+' src="'+src+'" integrity="'+sri+'"'+phase+'></script>')
        if case=='provider nonce' and index==2:tag=tag.replace(nonce,'VGVzdA==')
        if case=='missing integrity' and index==2:tag=tag.replace(' integrity="'+sri+'"','')
        if case=='ungranted' and index==2:tag=tag.replace(path(2),path(7))
        return tag
    first=unit(1,'boot',' defer')
    second=unit(2,'provider')
    base=('<!DOCTYPE html><html><head><meta http-equiv="Content-Security-Policy" '
          'content="script-src \'nonce-'+nonce+'\'">'
          '<title>Lab</title><style>body{margin:16px}video{width:384px;height:216px}'
          'button{width:128px;height:48px}#signal{width:112px;height:28px}'
          '#signal.ready{background-color:#148bac}#signal.requested{background-color:#269856}</style>')
    page=(base+first+'</head><body><section id="player"></section><div id="signal"></div>'
             +intro+'<article>'+model+second+'</article>')
    if case=='too many slots':
        page+=('<script'+attrs+'>window.n=1;</script>')*93
    if case in ('scaled','packed overflow'):
        count=7 if case=='scaled' else 4
        for i in range(3,count+1):
            size=48000 if case=='scaled' else 1460000
            units[path(i)]=(b'/*'+b'x'*size+b'*/\nwindow.extra=(window.extra||0)+1;')
            page+=unit(i,'extra'+str(i),' async' if i==3 else '')
        for i in range(40):
            page+='<script'+attrs+'>window.ticks=(window.ticks||0)+1;</script>'
        if case=='packed overflow':
            units[path(2)]=provider+b' '*1460000
            page=page.replace(integrity(provider),integrity(units[path(2)]))
    if case=='wrong integrity':units[path(2)]+=b' '
    return (page+'</body></html>').encode(),tuple(layers),units

class Handler(BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*args):pass
    def do_GET(self):
        s=self.server
        page,policies,assets=s.payload
        s.events.append(self.path)
        main=self.path=='/watch?v=aqz-KE-bpKQ'
        if ((not main and self.path not in assets) or
            self.headers.get('Accept-Encoding')!='identity' or
            self.headers.get('Host')!=f'127.0.0.1:{s.server_port}' or
            self.headers.get('Accept')!=('text/html' if main else 'text/javascript') or
            any(k in self.headers for k in ('Cookie','Authorization','Proxy-Authorization','Referer','Range'))):
            s.bad=True;self.send_error(400);return
        redirect=s.case=='redirect' and not main
        self.send_response(302 if redirect else 200)
        if redirect:self.send_header('Location','/unused.js')
        self.send_header('Connection','close')
        if main:
            for p in policies:self.send_header('Content-Security-Policy',p)
            self.send_header('Content-Security-Policy-Report-Only',"script-src 'none'")
        else:page=assets[self.path]
        mime='text/html' if main or s.case=='wrong mime' else 'text/javascript'
        self.send_header('Content-Type',mime+'; charset=utf-8')
        if s.case=='grouped':
            self.send_header('Transfer-Encoding','chunked');self.end_headers()
            for i in range(0,len(page),157):
                part=page[i:i+157]
                self.wfile.write(('%x\r\n'%len(part)).encode()+part+b'\r\n')
            self.wfile.write(b'0\r\n\r\n')
        else:
            self.send_header('Content-Length',str(len(page)))
            self.end_headers();self.wfile.write(page)

@contextmanager
def site(work):
    tls=test_context(work)
    with ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
        server.socket=tls.wrap_socket(server.socket,server_side=True)
        server.bad=False
        thread=Thread(target=server.serve_forever,daemon=True);thread.start()
        try:yield server
        finally:server.shutdown();thread.join(2)
