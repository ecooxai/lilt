#!/usr/bin/python3
"""Launch fresh C browser processes with only a loopback test site and private config."""
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from threading import Thread
import os,tempfile,subprocess,time,stat

class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        incoming.append((self.path,self.headers.get_all("User-Agent")))
        if self.path=="/go":
            self.send_response(302);self.send_header('Location','/ua');self.end_headers()
            return
        css=self.path=="/style.css"
        self.send_response(200);self.send_header("Content-Type","text/css" if css else "text/html");self.end_headers()
        self.wfile.write(b"p{color:red}" if css else b'<title>UA echo</title><link rel="stylesheet" href="/style.css"><p>local page</p>')
    def log_message(self,*args):pass

def run(*argv):
    p=subprocess.run(argv,env=env,text=True,capture_output=True,timeout=12)
    if p.returncode!=0:raise AssertionError((argv,p.stdout,p.stderr))
    return p.stdout.strip()

def verify(stage,expected):
    incoming.clear()
    dump=run("./build/lilt","--dump",f"http://127.0.0.1:{server.server_port}/go")
    assert "status=200" in dump and "css_rules=1" in dump,dump
    assert incoming==[(p,[expected]) for p in ("/go","/ua","/style.css")],incoming
    js=run("./build/lilt","--enable-local-scripts","--dump",str(script))
    assert f'title="{expected}"' in js and "scripts=1" in js,js
    print(f"{stage}: redirect + HTML + CSS + local navigator OK")

start=time.monotonic()
incoming=[]
with tempfile.TemporaryDirectory(dir="tmp") as work, ThreadingHTTPServer(("127.0.0.1",0),Handler) as server:
    Thread(target=server.serve_forever,daemon=True).start()
    root=Path(work).resolve()
    profile=root/"lilt-ua-profile";config=profile/"lilt"/"user-agent"
    env={**os.environ,"XDG_CONFIG_HOME":str(profile),"LILT_TEST_ISOLATED_UA":"1","NO_AT_BRIDGE":"1",
        "no_proxy":"127.0.0.1","NO_PROXY":"127.0.0.1"}
    script=root/"ua.html";script.write_text("<title>before</title><script>document.title=navigator.userAgent;</script>")
    default=run("./build/ua-test","default")
    reference=Path("tmp/chrome-navigator.ua")
    if reference.exists():assert default==reference.read_text().strip(),(default,reference.read_text())
    custom="Lilt QA/1.0 (demo; locale=en-US)"
    verify("Default",default)
    run("./build/ua-test","save")
    assert config.read_text()==custom and stat.S_IMODE(config.stat().st_mode)==0o600
    verify("Save + restart",custom)
    run("./build/ua-test","cancel")
    verify("Cancel + restart",custom)
    run("./build/ua-test","boundaries")
    print("Length, control characters and in-flight consistency OK")
    run("./build/ua-test","reset")
    assert not config.exists()
    verify("Reset + restart",default)
    config.write_bytes(b"Bad Agent\r\nInvalid: value")
    verify("Malformed local file fallback",default)
    server.shutdown()
print(f"Settings tests passed in {time.monotonic()-start:.3f}s")

