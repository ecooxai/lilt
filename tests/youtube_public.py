#!/usr/bin/python3
"""Interactive YouTube smoke test in an isolated Xvfb, not the user's preview.
No accounts, cookies, saved sessions or page script. Stage captures for review only.
Run: LILT_ISOLATED_SMOKE=1 xvfb-run -a -n 110 -s "-screen 0 1280x900x24" /usr/bin/python3 tests/youtube_public.py
"""
from datetime import datetime,timezone
from zoneinfo import ZoneInfo
from pathlib import Path
import hashlib,json,os,subprocess,tempfile,time
from subprocess import check_output, run


# A successful run means diagnostics were collected. It is not a playback
# or search success. Never copy these into the first-success record.
if not os.environ.get("LILT_ISOLATED_SMOKE") or os.environ.get("DISPLAY") in (":0",":100"):
    raise SystemExit("Run on a new private Xvfb with LILT_ISOLATED_SMOKE=1")
os.umask(0o077)
stage=Path(tempfile.mkdtemp(prefix="search-stage-",dir="tmp")).resolve()
def stamp():
    t=datetime.now(timezone.utc);start=datetime.fromisoformat("2026-12-14T09:02:07+00:00")
    return {"utc":t.isoformat(timespec="milliseconds"),"pacific":t.astimezone(ZoneInfo("America/Los_Angeles")).isoformat(timespec="milliseconds"),
        "elapsed_sec":round((t-start).total_seconds(),3)}
def cmd(*a):
    return check_output(a,text=True,timeout=6,stderr=subprocess.DEVNULL).strip()
def x(*a):
    return cmd("xdotool",*a)
def capture(n,phase):
    if proc.poll() is not None:raise RuntimeError("Lilt exited: "+str(proc.returncode))
    assert x("getwindowpid",wid)==str(proc.pid)
    f=stage/(n+".png");info={"file":f.name,"phase":phase,**stamp()}
    run(["import","-window",wid,"-silent",str(f)],check=True,timeout=8)
    info["sha256"]=hashlib.sha256(f.read_bytes()).hexdigest();report["frames"].append(info)
    (stage/"review.json").write_text(json.dumps(report,indent=2)+"\n")
    print(n,phase,info["utc"],flush=True)
urls={'watch':'https://www.youtube.com/watch?v=aqz-KE-bpKQ','search':'https://www.youtube.com/results?search_query=Big+Buck+Bunny'}
report={"commit_base":cmd("git","rev-parse","HEAD"),"binary":hashlib.sha256(Path("build/lilt").read_bytes()).hexdigest(),
    "environment":"Public YouTube, isolated Xvfb, no saved session, no remote scripts, CPU Cairo",
    "urls":urls,"query":"Big Buck Bunny","verified":False,"classification":"diagnostic only","frames":[]}
env={**os.environ,"XDG_CONFIG_HOME":str(stage/"config"),"NO_AT_BRIDGE":"1","SDL_AUDIODRIVER":"dummy"}
print("review",stage.name,flush=True)
for key,url in urls.items():
    proc=subprocess.Popen(["./build/lilt","--cpu",url],env=env,stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,stderr=(stage/(key+"-stderr.txt")).open("w"))
    try:
        deadline=time.monotonic()+20
        while True:
            if time.monotonic()>deadline or proc.poll() is not None:raise RuntimeError("Tab not ready")
            try:
                wid=x("search","--onlyvisible","--pid",str(proc.pid)).splitlines()[0]
                if wid and x("getwindowpid",wid)==str(proc.pid):
                    title=x("getwindowname",wid)
                    if "YouTube" in title or "Big Buck" in title or time.monotonic()>deadline-16:break
            except (subprocess.CalledProcessError,IndexError):pass
            time.sleep(.2)
        print(key, "YouTube" if "YouTube" in title else "Other or untitled",flush=True)
        x("windowfocus","--sync",wid);time.sleep(.5)
        capture(key+"1","Initial")
        x("key","Escape")
        if key=='watch':
            x("key","k")
            time.sleep(1.25);capture(key+"2","YouTube play shortcut")
            time.sleep(2.15);capture(key+"3","Check player and playhead")
        else:
            x("key","slash");time.sleep(.35)
            capture(key+"2","YouTube search shortcut")
            x("key","Page_Down");time.sleep(.4)
            capture(key+"3","Inspect lower results")
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:proc.wait(timeout=4)
            except subprocess.TimeoutExpired:proc.kill();proc.wait()
    result=run(["./build/lilt","--dump",url],env=env,capture_output=True,text=True,timeout=20)
    print(key,result.stdout[:210],result.returncode,flush=True)
