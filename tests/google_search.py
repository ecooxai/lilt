#!/usr/bin/python3
"""Interactive Google smoke test in an isolated Xvfb, not the user's preview.
No accounts, cookies, saved sessions or page script. Stage captures for review only.
Run: LILT_ISOLATED_SMOKE=1 xvfb-run -a -n 110 -s "-screen 0 1280x900x24" /usr/bin/python3 tests/google_search.py
"""
from datetime import datetime,timezone
from zoneinfo import ZoneInfo
from pathlib import Path
import hashlib,json,os,subprocess,tempfile,time
from subprocess import check_output, run


# Captures are not milestone proof until a reviewer confirms actual search results.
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
report={"commit":cmd("git","rev-parse","HEAD"),"binary":hashlib.sha256(Path("build/lilt").read_bytes()).hexdigest(),
    "environment":"Synthetic public Google query, new isolated Xvfb, no cookies, scripts disabled, CPU Cairo",
    "query":"W3C HTML","verified":False,"frames":[]}
env={**os.environ,"XDG_CONFIG_HOME":str(stage/"config"),"NO_AT_BRIDGE":"1"}
proc=subprocess.Popen(["./build/lilt","--cpu","https://www.google.com/"],env=env,stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,stderr=(stage/"stderr.txt").open("w"))
print("review",stage.name,flush=True)
try:
    deadline=time.monotonic()+22
    while True:
        if time.monotonic()>deadline or proc.poll() is not None:raise RuntimeError("Google tab not ready: "+str(proc.poll()))
        try:
            wid=x("search","--onlyvisible","--pid",str(proc.pid)).splitlines()[0]
            if wid and x("getwindowpid",wid)==str(proc.pid):
                title=x("getwindowname",wid)
                if title.lower().startswith("google"):break
        except (subprocess.CalledProcessError,IndexError):pass
        time.sleep(.2)
    x("windowfocus","--sync",wid);time.sleep(.5)
    capture("01","Google start")
    x("key","Escape");x("key","Tab");time.sleep(.15)
    x("type","--delay","49",report["query"]);time.sleep(.4)
    capture("02","Entered query")
    report["submitted"]=stamp();x("key","ctrl+Return")
    time.sleep(.65)
    end=time.monotonic()+19
    last=None
    while time.monotonic() < end:
        title=x("getwindowname",wid)
        if title!=last:
            last=title;stable=time.monotonic()
        if not title.lower().startswith("https://") and time.monotonic()-stable>=1.6:break
        time.sleep(.2)
    capture("03","After submit; must show real results to qualify")
    x("key","Page_Down");time.sleep(.4)
    capture("04","Visible lower page")
finally:
    if proc.poll() is None:
        proc.terminate()
        try:proc.wait(timeout=4)
        except subprocess.TimeoutExpired:proc.kill();proc.wait()
