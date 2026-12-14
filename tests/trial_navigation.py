#!/usr/bin/python3
"""Independent HTTPS origins and private roots; no proxy or public network."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from threading import Thread
import time
import zlib
from trial_network import test_context, POLICY


def png(width):
    def chunk(marker,payload):
        return struct.pack(">I",len(payload))+marker+payload+struct.pack(">I",zlib.crc32(marker+payload))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",width,1,8,2,0,0,0))+
            chunk(b"IDAT",zlib.compress(bytes([0])+bytes((23,103,202))*width))+chunk(b"IEND",b""))


PAGE=b"""<!doctype html><title>Pending</title><link rel="stylesheet" href="/theme.css">
<body><div id="marker"></div><img src="/icon.png"><video poster="/poster.png"></video>
<script src="/start.js"></script></body>"""


class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass

    def do_GET(self):
        host=self.server
        host.paths.append(self.path)
        slow=drip=False
        if self.path=="/document":
            mime,body="text/html",PAGE
            if host.side=="A":
                n=host.paths.count(self.path)
                if n==1:
                    mime,body="application/octet-stream",b"resource only"
                drip=n==2
        elif self.path=="/theme.css":
            slow=host.side=="B" and host.paths.count(self.path)==1
            mime="text/css"
            body=b"#marker {width: 173px; height: 51px; background: green}"
            if slow:
                body=b"#marker {width: 456px; height: 82px; background: red}"
        elif self.path in ("/icon.png","/poster.png"):
            mime,body="image/png",png(11 if self.path=="/icon.png" else 19)
        elif self.path=="/start.js":
            mime,body="text/javascript",("document.title='%s';document.addEventListener('visibilitychange',()=>{})"%host.side).encode()
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type",mime)
        self.send_header("X-Content-Type-Options","nosniff")
        if mime=="text/html":
            self.send_header("Content-Security-Policy", POLICY+"; style-src 'self'; img-src 'self'")
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        try:
            if drip:
                for octet in body:
                    self.wfile.write(bytes([octet]))
                    host.bytes_written+=1
                    time.sleep(.045)
            else:
                if slow:
                    host.indicator.touch()
                    time.sleep(.65)
                self.wfile.write(body)
        except OSError:
            if not (slow or drip):
                raise


def main():
    with ExitStack() as stack:
        folder=Path(stack.enter_context(tempfile.TemporaryDirectory(dir="tmp"))).resolve()
        tls=test_context(folder)
        servers=[]
        for label in ("A","B"):
            server=stack.enter_context(ThreadingHTTPServer(("127.0.0.1",0),Handler))
            server.side=label
            server.indicator=folder/"loading-css"
            server.paths=[]
            server.bytes_written=0
            server.socket=tls.wrap_socket(server.socket,server_side=True)
            Thread(target=server.serve_forever,args=(.05,),daemon=True).start()
            stack.callback(server.shutdown)
            servers.append(server)
        env={**os.environ,"XDG_CONFIG_HOME":str(folder),"NO_AT_BRIDGE":"1","SDL_AUDIODRIVER":"dummy"}
        cmd=["./build/trial-gtk",*[str(s.server_port) for s in servers],str(folder/"root.pem"),"navigation"]
        proc=subprocess.run(cmd,env=env,stdout=subprocess.PIPE,text=True,timeout=24)
        print(proc.stdout,flush=True)
        a,b=servers
        print("Navigation HTTPS:",a.paths,b.paths,flush=True)
        proc.check_returncode()
        expected=["/document","/theme.css","/icon.png","/poster.png","/start.js"]
        assert a.paths==["/document"]*4+expected and 2<=a.bytes_written<40
        assert b.paths==expected[:2]+expected
        assert "Transfer scope:" in proc.stdout and "Scoped GTK:" in proc.stdout
        print("Navigation: 16 requests accounted, no stale dispatch")


if __name__=="__main__":
    main()
