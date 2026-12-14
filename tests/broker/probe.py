#!/usr/bin/python3
"""Private CA, two pinned resources, fixed synthetic observer. No public hosts."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
import os
import ssl
import struct
import subprocess
import sys
import tempfile
from threading import Thread,Event
import time

sys.path[:0]=[str(Path('tests/observer').resolve()),str(Path('tests').resolve())]
from synthetic import examples
from check import BINARY,check,require,executable_id,take
from trial_network import test_context

BROKER=Path("build/broker/lilt-broker").resolve()
PAGE="/lesson"
SCRIPT="/next.js"
TRANSCRIPT,EXPECTED=examples()["transfer"]
OBS_DIGEST=executable_id(BINARY)
BROKER_DIGEST=executable_id(BROKER)


def decode(packet):
    records={}
    pos=16
    for path in (PAGE,SCRIPT):
        status,hops,*lengths=struct.unpack_from("=6I",packet,pos)
        pos+=24
        parts=[]
        for n in lengths:
            parts.append(packet[pos:pos+n])
            pos+=n
        require(status==200 and not hops and parts[0]==("https://lilt.invalid"+path).encode())
        records[path]=(parts[1].decode(),parts[2].decode(),parts[3])
    require(pos==len(packet))
    return records


RECORDS=decode(TRANSCRIPT)


def certificate(folder,dns,issuer=None):
    # The temporary test CA and leaf exist only within this one run.
    # Never install roots or alter system DNS, trust or proxy settings.
    folder.mkdir(mode=0o700)
    test_context(folder)
    issuer=issuer or folder
    conf=folder/"test.cfg"
    conf.write_text("basicConstraints=critical,CA:FALSE\nsubjectAltName=DNS:"+dns+
                    "\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n")
    subprocess.run(["openssl","x509","-req","-in","host.req","-CA",str(issuer/"root.pem"),"-CAkey",str(issuer/"root.key"),
                    "-CAcreateserial","-days","1","-extfile","test.cfg","-out","test.pem"],
                   cwd=folder,check=True,timeout=5,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(folder/"test.pem",folder/"host.key")
    return context


class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass

    def do_GET(self):
        s=self.server
        s.seen.append(self.path if self.path in RECORDS else "other")
        if self.path not in RECORDS:
            self.send_error(404)
            return
        if self.headers.get("Host")!="lilt.invalid" or self.headers.get("Accept-Encoding")!="identity" or any(
                h in self.headers for h in ("Cookie","Authorization","Proxy-Authorization","Referer","Origin")):
            s.clean=False
        mime,csp,payload=RECORDS[self.path]
        case=s.case
        first=self.path==PAGE
        if first and case=="redirect":
            self.send_response(302)
            self.send_header("Location","https://other.invalid/rejected")
            self.send_header("Content-Length","0")
            self.end_headers()
            return
        if first and case=="scope":
            payload=payload.replace(b"/next.js",b"/else.js")
        if first and case=="policy":
            csp="default-src 'none'"
        if not first and case=="mime":
            mime="text/plain"
        if not first and case=="changed":
            payload=payload[:-1]+b"!"
        self.send_response(200)
        self.send_header("Content-Type",mime)
        if csp:
            self.send_header("Content-Security-Policy",csp)
        self.send_header("X-Content-Type-Options","nosniff")
        if first and case=="headers":
            self.send_header("X-Observation","n"*4096)
        if first and case=="refresh":
            self.send_header("Refresh","0; url=https://other.invalid/rejected")
        if first and case=="cookies":
            self.send_header("Set-Cookie","fixture=unused")
        if first and case=="encoding":
            self.send_header("Content-Encoding","identity")
        self.send_header("Content-Length",str(len(payload)+(1 if case=="large" and first else 0)))
        self.end_headers()
        try:
            if case=="cancel" and not first:
                self.wfile.write(payload[:1])
                s.pending.set()
                time.sleep(.85)
                self.wfile.write(payload[1:])
            elif case=="deadline":
                self.wfile.write(payload[:1])
                time.sleep(.92)
                self.wfile.write(payload[1:])
            elif not first and case=="short":
                self.wfile.write(payload[:8])
            elif not (case=="large" and first):
                self.wfile.write(payload)
        except OSError:
            pass


def transfer(folder,tls,name,expect,paths):
    start=time.monotonic()
    with ExitStack() as stack:
        s=stack.enter_context(ThreadingHTTPServer(("127.0.0.1",0),Handler))
        s.case=name
        s.seen=[]
        s.pending=Event()
        s.clean=True
        s.names=[]
        tls.set_servername_callback(lambda sock,dns,ctx:s.names.append(dns=="lilt.invalid"))
        s.socket=tls.wrap_socket(s.socket,server_side=True)
        Thread(target=s.serve_forever,args=(.03,),daemon=True).start()
        stack.callback(s.shutdown)
        p=subprocess.Popen([str(BROKER),str(s.server_port)],cwd=folder,env={},close_fds=True,bufsize=0,
                           stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
        try:
            if name=="cancel":
                require(s.pending.wait(2),"request did not reach partial body")
                require(p.stdin.write(b"C")==1)
            data=take(p,len(TRANSCRIPT)+1,start+4)
            rc=p.wait(timeout=max(.01,start+4-time.monotonic()))
        finally:
            if p.poll() is None:
                p.kill()
            p.wait(timeout=2)
            p.stdout.close()
            p.stdin.close()
        require(not (Path("/proc")/str(p.pid)).exists(),"broker not reaped")
        require(executable_id(BROKER)==BROKER_DIGEST)
        require(rc==expect and s.seen==paths and s.clean,
                (name,"unexpected broker state",rc,s.seen,s.clean,s.names))
        require(s.names and all(s.names),(name,"fixture hostname"))
        if expect:
            require(not data,"partial handoff")
        else:
            require(data==TRANSCRIPT and len(data)<4096,"fixture mismatch")
            require(EXPECTED==(0,2,2,0,0,0,31))
            check("approved-replay",data,EXPECTED,OBS_DIGEST)
        elapsed=time.monotonic()-start
        if name=="cancel":
            require(elapsed<.8,"cancel did not interrupt pending transfer")
        if name=="deadline":
            require(1.4<=elapsed<2.3,"deadline drift")
        print(name,"PASS",rc,len(paths),"requests",len(data),"bytes",f"{elapsed:.3f}s",flush=True)


def main():
    with tempfile.TemporaryDirectory(dir="tmp") as tmp:
        root=Path(tmp).resolve()
        valid=certificate(root/"valid","lilt.invalid")
        untrusted=certificate(root/"other","lilt.invalid")
        wrong_name=certificate(root/"unmatched","incorrect.invalid",root/"valid")
        both=[PAGE,SCRIPT]
        cases=[
            ("positive",valid,0,both),("untrusted",untrusted,21,[]),
            ("wrong-name",wrong_name,21,[]),("redirect",valid,22,[PAGE]),
            ("policy",valid,23,[PAGE]),("cookies",valid,23,[PAGE]),
            ("encoding",valid,23,[PAGE]),("large",valid,24,[PAGE]),
            ("headers",valid,24,[PAGE]),("refresh",valid,23,[PAGE]),
            ("scope",valid,25,[PAGE]),("mime",valid,23,both),
            ("changed",valid,25,both),("short",valid,24,both),
            ("cancel",valid,26,both),("deadline",valid,27,both),
            ("fresh",valid,0,both),
        ]
        for name,tls,rc,paths in cases:
            transfer(root/"valid",tls,name,rc,paths)
        print("PASS",len(cases),"private TLS cases; two exact transfers through two fresh observers")
        print("Broker sha256",BROKER_DIGEST)
        print("Observer sha256",OBS_DIGEST)


if __name__=="__main__":
    main()
