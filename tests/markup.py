#!/usr/bin/python3
"""Loopback document tokenization, parent links, host policy and fail-closed tests."""
import os
import select
import shutil
import struct
import subprocess
import tempfile
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread

HOST=Path('build/lilt').resolve()
WORKER=HOST.with_name('lilt-markup')
ABI=0x4c4d4b01
def inspect(body):
    with subprocess.Popen([WORKER],env={'LANG':'C','TZ':'UTC'},cwd='/',
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL) as p:
        assert select.select([p.stdout],[],[],1.5)[0]
        assert struct.unpack('=4I',p.stdout.read(16))==(ABI,4194304,65536,131072)
        root=Path('/proc')/str(p.pid)
        flags=dict(line.split(':',1) for line in (root/'status').read_text().splitlines())
        assert int(flags['Seccomp'])==2 and int(flags['NoNewPrivs'])==1
        assert {x.name for x in (root/'fd').iterdir()}=={'0','1','2'}
        buf,_=p.communicate(struct.pack('=II',ABI,len(body))+body,timeout=3)
        assert p.returncode==0
        abi,n,count,attrs,flag=struct.unpack('=5I',buf[:20])
        assert abi==ABI and n==len(body) and len(buf)==20+36*count+16*attrs
        rows=list(struct.iter_unpack('=9I',buf[20:20+36*count]))
        return rows,attrs,flag

rows,attrs,bad=inspect(b'<div><p title="a > b">green</p><p>blue</p></div>')
assert not bad and attrs==1 and [r[8] for r in rows if r[6] in (1,3)]==[3,4,5,4,8]
rows,_,bad=inspect(b'<script>let a=3 < 5</script><title>Hi</title>')
assert not bad and len(rows)==4 and rows[0][2]-rows[0][1]==len(b'let a=3 < 5')
assert inspect(b'<!-- ordinary unclosed comment')[2]==1
assert inspect(b'<p title="partial')[2]==1
assert inspect(b'<div>'*140)[2]==2
assert inspect(b'<br>'*65537)[2]==2
assert inspect(b'')[0]==[]
print('Markup IPC: ready, offsets, implicit body, raw text, recovery and ceilings')
if sys.argv[1:]==['--wire']:sys.exit(0)
pages={
    'simple':b'<title>Port &amp; Sea</title><p>Overcast <b>sky</b>.</p>',
    'attrs':b'<html><body class=sky><style>.sky{background:#dff5ff}</style><p>Green</p></body></html>',
    'raw':b'<TITLE>Morning</TITLE><script>if (4 < 8) document.title="Bad"</script><p>day</p>',
    'copy':'<title>Spring</title><body><p>Flowers 🌷</p><div>海と空</div>'.encode(),
    'auto':b'<!-- comment --><ul><li>One<li>Two</ul><p>Three<div>Four</div>',
    'recover':b'<title>Day</title><p>Visible</p><!--unfinished',
}
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        data=pages[self.path[1:]]
        self.send_response(200)
        self.send_header('Content-Type','text/html; charset=utf-8')
        self.send_header('Content-Length',str(len(data)))
        self.send_header('Content-Security-Policy',"script-src 'none'")
        self.end_headers()
        self.wfile.write(data)
def run(url,output,exe=HOST):
    return subprocess.run([exe,'--dump','--cpu','--screenshot',output,url],
            timeout=7,capture_output=True,text=True,env=dict(os.environ,no_proxy="127.0.0.1",NO_PROXY="127.0.0.1"))
with tempfile.TemporaryDirectory(dir='tmp') as folder, ThreadingHTTPServer(('127.0.0.1',0),Handler) as server:
    root=Path(folder).resolve()
    thread=Thread(target=server.serve_forever,kwargs={'poll_interval':0.05},daemon=True)
    thread.start()
    base=f'http://127.0.0.1:{server.server_port}/'
    try:
        for name,data in pages.items():
            local=root/(name+'.html');local.write_bytes(data)
            network=run(base+name,root/'remote.png')
            trusted=run(local,root/'local.png')
            assert not network.returncode and not trusted.returncode,(name,network.stderr,trusted.stderr)
            assert 'scripts=0' in network.stdout
            assert network.stdout.split(' title=')[1].split(' elapsed_ms')[0]==trusted.stdout.split(' title=')[1].split(' elapsed_ms')[0]
            assert (root/'local.png').read_bytes()==(root/'remote.png').read_bytes(),name
        detached=root/'no-parser'
        shutil.copy2(HOST,detached)
        missing=run(base+'simple',root/'skipped.png',detached)
        assert missing.returncode!=0 and 'HTML parser unavailable' in missing.stderr
        assert not (root/'skipped.png').exists()
        print('Markup loopback: 6 identical CPU renders and fail-closed missing worker')
    finally:
        server.shutdown();thread.join(timeout=2)
