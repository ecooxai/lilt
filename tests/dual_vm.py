#!/usr/bin/python3
"""OS containment, isolated profile, real local HTML & module execution on both VMs."""
import hashlib
import json
import os
from pathlib import Path
import re
import select
import struct
import subprocess as sp
import tempfile
import time

BUILD=Path("build").resolve()
LILT=BUILD/"lilt"
workers={"v8":BUILD/"lilt-js-v8","quickjs":BUILD/"lilt-js"}
def verify_worker(path,interactive):
    args=[path]+(["--local-events"] if interactive else [])
    with sp.Popen(args,stdin=sp.PIPE,stdout=sp.PIPE,stderr=sp.PIPE,cwd="/",close_fds=True,
                  env={"LANG":"C","TZ":"UTC"}) as p:
        try:
            assert select.select([p.stdout],[],[],2)[0],"missing worker handshake"
            ready=p.stdout.read(16)
            assert len(ready)==16,(path,p.poll())
            magic,abi,mode,capacity=struct.unpack("=IIII",ready)
            assert magic==0x52445931 and mode==int(interactive) and abi and 0<capacity<=2**21
            proc=Path("/proc")/str(p.pid)
            status=dict(line.split(":",1) for line in (proc/"status").read_text().splitlines())
            assert int(status["NoNewPrivs"])==1 and int(status["Seccomp"])==2
            assert int(status["Threads"])==1 and {x.name for x in (proc/"fd").iterdir()}=={"0","1","2"}
            assert int(status["VmRSS"].split()[0]) < 96*1024
            limits=(proc/"limits").read_text()
            assert re.search(r"Max cpu time\s+1\s+1\s",limits)
            if path==workers["v8"]:
                assert re.search(r"Max data size\s+100663296\s+100663296\s",limits)
                assert not any("rwx" in row for row in (proc/"maps").read_text().splitlines())
            p.stdin.close()
            assert p.wait(timeout=2)==2 and p.stdout.read()==b""
            assert p.stderr.read()==b""
            return dict(rss_kib=int(status["VmRSS"].split()[0]),threads=1,no_new_privs=True,seccomp=2,mode=mode)
        finally:
            if p.poll() is None:p.kill();p.wait()
def run(*args,expected=0,program=LILT):
    r=sp.run([str(program),*map(str,args)],env=env,capture_output=True,text=True,timeout=5)
    assert r.returncode==expected,(r.returncode,r.stderr,r.stdout);return r.stdout
def check(body,title,engine,*,override=True,enabled=True,count=1):
    file.write_text('<!DOCTYPE html><html><head><title>start</title></head><body>'+body+'</body></html>')
    flags=["--js-engine",engine] if override else []
    if enabled:flags+=["--enable-local-scripts"]
    result=run("--dump",*flags,file)
    assert f'js_engine={engine} ' in result and f'title="{title}"' in result and f'scripts={count} ' in result,result
    return round(float(result.split("elapsed_ms=")[1].split()[0]),3)
start=time.monotonic()
if not re.fullmatch(r":[0-9]+(?:[.]0)?",os.environ.get("DISPLAY","")) or int(os.environ["DISPLAY"][1:].split(".")[0]) < 230:
    raise SystemExit("Use a private Xvfb display, e.g. xvfb-run -a -n 250.")
report={}
with tempfile.TemporaryDirectory(dir="tmp") as root:
    root=Path(root).resolve()
    profile=root/"lilt-v8-test-profile";cfg=profile/"lilt"/"js-engine"
    env=dict(os.environ,XDG_CONFIG_HOME=str(profile),NO_AT_BRIDGE="1",LANG="C.UTF-8")
    file=root/"index.html"
    default=run("--js-worker").strip()
    assert default=="lilt-js-v8"
    code='<script>document.title=typeof Intl==="object"?"V8":"QuickJS"</script>'
    check(code,"V8","v8",override=False)
    # A minimal package and an incomplete dual package are distinct.
    stage=root/"bin";stage.mkdir()
    for f in ("lilt","lilt-js","lilt-markup","lilt-raster"):os.link(BUILD/f,stage/f)
    mini=stage/"lilt"
    assert run("--js-worker",program=mini).strip()=="lilt-js"
    result=run("--dump","--enable-local-scripts",file,program=mini)
    assert 'title="QuickJS"' in result and "scripts=1 " in result,result
    wanted="lilt-js-v8.required"
    os.link(BUILD/wanted,stage/wanted)
    for broken in ("absent","symlink"):
        if broken=="symlink":(stage/"lilt-js-v8").symlink_to(BUILD/"lilt-js")
        assert run("--js-worker",program=mini).strip()=="lilt-js-v8"
        result=run("--dump","--enable-local-scripts",file,program=mini)
        assert 'title="start"' in result and "scripts=-1 " in result and "js_engine=v8 " in result,result
    report["default"]=default
    for name,path in workers.items():
        report[name]={"sha256":hashlib.sha256(path.read_bytes()).hexdigest(),
                      "isolation":[verify_worker(path,b) for b in (False,True)]}
    sp.run([BUILD/"test-js-choice"],env=env,check=True,timeout=12)
    assert cfg.read_text()=="v8" and not (cfg.stat().st_mode&0o077)
    assert run("--js-worker").strip()=="lilt-js-v8"
    run("--js-engine","not-a-worker",expected=2)
    check(code,"V8","v8",override=False)
    check(code,"QuickJS","quickjs")
    check(code,"V8","v8",override=False)
    check(code,"start","v8",enabled=False,count=0)
    cfg.write_bytes(b"v8\0x")
    run("--js-worker",expected=2)
    check(code,"start","invalid",override=False,count=-1)
    (root/"dep.mjs").write_text("export const meaning=42;")
    modules='<link rel="modulepreload" href="dep.mjs"><script type="module">import {meaning} from "./dep.mjs";document.title="module-"+meaning</script>'
    denied='<script>document.title=[typeof process,typeof require,typeof Deno,typeof read,typeof load,typeof WebAssembly,typeof fetch].join(",")</script>'
    for name,path in workers.items():
        cfg.write_text(name)
        assert run("--js-worker").strip()==path.name
        tests=report[name]["page_ms"]={}
        tests["identity"]=check(code,"V8" if name=="v8" else "QuickJS",name,override=False)
        tests["globals"]=check(denied,",".join(["undefined"]*7),name)
        tests["dom"]=check('<div id="d">start</div><script>Promise.resolve(42).then(n=>{d.textContent=String(n);document.title=d.textContent+new URL("https://a.invalid/?b=ok").searchParams.get("b")})</script>',"42ok",name)
        tests["utf16"]=check(r'<script>const x="\ud83d\ude09";document.title=[x.length,x.charCodeAt(0),x.charCodeAt(1)].join("/")</script>',"2/55357/56841",name)
        tests["round_trip"]=check(r'<div id="d"></div><script>const x="a\ud83d\ude09z";d.textContent=x;document.title=[x===d.textContent,d.textContent.length].join("/")</script>',"true/4",name)
        tests["encoder"]=check(r'<script>const x=new TextEncoder().encode("\ud83d\ude09");document.title=Array.from(x).join("/")</script>',"240/159/152/137",name)
        tests["json"]=check('<script>JSON.stringify=()=>42;try{Response.json(Symbol())}catch(e){document.title=e.name}</script>',"TypeError",name)
        tests["borrowed"]=check('<div id="a"></div><div id="b"></div><script>const first=a,second=b;const id=Object.getOwnPropertyDescriptor(first,"id");id.set.call(second,"c");let e;try{id.set.call({},"x")}catch(err){e=err.name}document.title=[first.id,second.id,e].join("/")</script>',"a/c/TypeError",name)
        tests["module"]=check(modules,"module-42",name)
        tests["async_import"]=check('<link rel="modulepreload" href="dep.mjs"><script>import("./dep.mjs").then(m=>document.title=String(m.meaning))</script>',"42",name)
        tests["many_nodes"]=check('<i>i</i>'*60+'<script>document.title=String(document.querySelectorAll("i").length)</script>',"60",name)
        tests["timeout"]=check('<script>while(true){}</script>',"start",name,count=-1)
        tests["recovery"]=check('<script>document.title="fresh"</script>',"fresh",name)
    check('<script>document.title=new Intl.NumberFormat("en-US").format(1234567)</script>',"1,234,567","v8")
report["wall_s"]=round(time.monotonic()-start,3)
Path("tmp/dual-vm-report.json").write_text(json.dumps(report,indent=2)+"\n")
print(json.dumps(report,indent=2))
