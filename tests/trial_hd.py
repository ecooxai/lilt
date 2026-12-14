#!/usr/bin/python3
"""Two ephemeral HTTPS origins; ordinary GETs, byte ranges, and a visible GTK player."""
import argparse
import hashlib
import json
import os
import re
import subprocess
import tempfile
import time
from contextlib import ExitStack
from http.server import ThreadingHTTPServer
from pathlib import Path
from threading import Thread
from trial_gtk import Sender
from trial_network import test_context, sri


class WindowHandler(Sender):
    def do_GET(self):
        if self.path != "/chart.webm":
            return super().do_GET()
        self.server.paths.append(self.path)
        match = re.fullmatch(r"bytes=(\d+)-(\d+)", self.headers.get("Range", ""))
        if not match or not self.server.video:
            self.send_error(400)
            return
        first, last = map(int,match.groups())
        full = len(self.server.video)
        if not (0 <= first <= last and first < full and last-first < 65536):
            self.send_error(416)
            return
        last = min(last,full-1)
        self.server.windows.append((first,last))
        payload = self.server.video[first:last+1]
        self.send_response(206)
        self.send_header("Content-Type","video/webm")
        self.send_header("ETag",'"changed"' if self.server.changed and first>=5*65536 else self.server.etag)
        self.send_header("Content-Length",str(len(payload)))
        self.send_header("Content-Range",f"bytes {first}-{last}/{full}")
        self.send_header("X-Content-Type-Options","nosniff")
        self.end_headers()
        self.wfile.write(payload)
        self.server.delivered.update(payload)


BOOT = b"""
(async()=>{
  const m=await (await fetch('/player.json')).json();
  globalThis.representation=Object.freeze(m);
  const controller=document.createElement('script');
  controller.src=m.url; controller.integrity=m.integrity;
  controller.onerror=()=>{document.title='Error loading player'};
  document.body.appendChild(controller);
})().catch(e=>document.title='Error in bootstrap: '+e.name)
"""
PLAYER = b"""
const video=document.getElementById('stage'), action=document.getElementById('advance');
const statusLine=document.getElementById('caption');
const ms=new MediaSource();
let track,position=0,loaded=0,total=0,goal=5;
function fail(e){document.title='Error: '+e.name}
function status(label) {
  if(document.title==='Source changed')return;
  const clock=Math.round(video.currentTime*1000), size=video.videoWidth+'x'+video.videoHeight;
  document.title=label+':'+loaded+':'+size+':'+clock;
  statusLine.textContent=label+'  /  '+(clock/1000).toFixed(2)+' s  /  '+size+'  /  '+loaded+' byte ranges';
}
async function next(){
  try{
    const first=position, last=first+65535;
    const r=await fetch('/chart.webm',{headers:{Range:'bytes='+first+'-'+last}});
    if(r.status!==206||r.redirected)throw Error('partial response required');
    const range=r.headers.get('content-range');
    const size=Number(range.split('/')[1]);
    if(!total)total=size;
    if(r.url!==window.origin+representation.asset||r.headers.get('etag')!==representation.etag||
       r.headers.get('content-type')!==representation.mime||total!==representation.size){
      action.onclick=null;action.textContent='Reload required';document.title='Source changed';return
    }
    const end=Math.min(total-1,last);
    if(size!==total||range!=='bytes '+first+'-'+end+'/'+total)throw Error('bad offset');
    const bytes=await r.arrayBuffer();
    if(bytes.byteLength!==end-first+1)throw Error('wrong size');
    position=end+1;
    track.appendBuffer(bytes);
  }catch(e){fail(e)}
}
ms.onsourceopen=()=>{
  track=ms.addSourceBuffer('video/webm; codecs="vp9,opus"');
  track.onerror=()=>fail(Error('append'));
  track.onupdateend=()=>{
    loaded++;
    if(position<total&&loaded<goal){next();return}
    if(position===total){ms.endOfStream();action.textContent='All ranges loaded';return}
    if(loaded===5){
      document.title='Ready:5';action.textContent='Play';
      statusLine.textContent='Ready  /  Synthetic source  /  5 byte ranges';
    } else action.textContent='Finish download';
  };
  next();
};
action.onclick=()=>{
  if(goal===5&&loaded===5&&!video.currentTime){
    action.textContent='Get more ranges';
    video.play().then(()=>status('Playing'),fail);
  }else if(goal===5&&loaded===5){goal=13;next()}
  else if(goal===13&&loaded===13){goal=64;next()}
};
video.onplaying=()=>status('Playing');
video.ontimeupdate=()=>{if(!video.ended)status(video.paused?'Paused':'Playing')};
video.onpause=()=>status('Paused');
video.onended=()=>status('Ended');
video.onerror=()=>fail(Error('media'));
video.src=URL.createObjectURL(ms);
"""
PAGE = """<!DOCTYPE html><meta charset="utf-8"><title>Opening</title>
<style>
body{background:#101725;color:#f6f9ff;font:16px Sans;margin:28px 42px}
h1{font-size:26px; margin:10px 0} p{margin:11px 0;color:#b8cde7}
#badge{color:#74e3d6;font-weight:bold}button{padding:8px 18px}
</style>
<p id="badge">LILT   /   PRIVATE HTTPS   /   SYNTHETIC STREAM</p>
<h1>720p motion and sound check</h1>
<video id="stage" width="704" height="396" controls></video>
<p id="caption">Loading player…</p><button id="advance" type="button">Loading…</button>
<p>VP9 + Opus  ·  Timed audio only  ·  No device access</p>
<script src="/boot.js" integrity="HASH"></script>"""


def run():
    ap=argparse.ArgumentParser()
    ap.add_argument("--changed",action="store_true")
    changed=ap.parse_args().changed
    start=time.monotonic()
    with ExitStack() as stack:
        Path("tmp/realrate").mkdir(exist_ok=True)
        folder=Path(stack.enter_context(tempfile.TemporaryDirectory(dir="tmp/realrate")))
        subprocess.run(["sh","media/realrate/fixtures.sh",str(folder)],check=True,timeout=40)
        video=(folder/"pattern.webm").read_bytes()
        assert 13*65536 < len(video) <= 32*65536
        tls=test_context(folder.resolve())
        etag='"'+hashlib.sha256(video).hexdigest()+'"'
        content={
            "/lab":("text/html",PAGE.replace("HASH",sri("sha256",BOOT)).encode()),
            "/boot.js":("text/javascript",BOOT),
            "/player.json":("application/json",json.dumps({
                "url":"/player.js","integrity":sri("sha384",PLAYER),"mime":"video/webm",
                "size":len(video),"asset":"/chart.webm","etag":etag}).encode()),
            "/player.js":("text/javascript",PLAYER)
        }
        done={"/next":("text/html",b'<!doctype html><title>Done</title><script src="/done.js"></script>'),
              "/done.js":("text/javascript",b"document.title='Next origin'")}
        servers=[]
        for files in (content,done):
            server=stack.enter_context(ThreadingHTTPServer(("127.0.0.1",0),WindowHandler))
            server.files=files;server.paths=[];server.windows=[]
            server.video=video if files is content else None
            server.etag=etag;server.changed=changed;server.delivered=hashlib.sha256()
            server.socket=tls.wrap_socket(server.socket,server_side=True)
            Thread(target=server.serve_forever,args=(.05,),daemon=True).start()
            stack.callback(server.shutdown)
            servers.append(server)
        env={**os.environ,"no_proxy":"127.0.0.1","NO_PROXY":"127.0.0.1",
             "NO_AT_BRIDGE":"1","SDL_AUDIODRIVER":"dummy","XDG_CONFIG_HOME":str(folder.resolve())}
        env["LILT_HD_CHANGED"]="1" if changed else "0"
        if changed:env.pop("LILT_TEST_VISUALS",None)
        ports=[str(server.server_port) for server in servers]
        command=["./build/trial-gtk",*ports,str((folder/"root.pem").resolve()),"hd"]
        proc=subprocess.run(command,env=env,stdout=subprocess.PIPE,text=True,timeout=27)
        print(proc.stdout,flush=True)
        a,b=servers
        print("HTTPS:",a.paths,b.paths,flush=True)
        proc.check_returncode()
        expected=[(i,min(i+65535,len(video)-1)) for i in range(0,len(video),65536)]
        if changed:expected=expected[:6]
        assert a.windows==expected and not b.windows
        assert a.delivered.digest()==hashlib.sha256(video[:expected[-1][1]+1]).digest()
        assert a.paths==list(content)+["/chart.webm"]*len(expected) and b.paths==list(done)
        if changed:
            assert "HD identity changed: five verified pieces" in proc.stdout
            assert "HD navigation:" in proc.stdout and "HD EOS" not in proc.stdout
            print("HD changed ETag: refused sixth range before append, no further ranges")
            return
        assert proc.stdout.count("HD GTK ")==3
        assert "HD stall held" in proc.stdout and "144000 timed samples" in proc.stdout
        assert "HD navigation:" in proc.stdout
        print(f"HD private GTK: {len(expected)} exact ranges, {len(video)} bytes, "
              f"3 mapped colors, pause, stall, resume and navigation in {time.monotonic()-start:.3f}s")


if __name__=="__main__":
    run()
