#!/usr/bin/python3
"""Manage only Lilt's explicit, marked :100 preview. Never target an unmarked process."""
import os,sys,fcntl,subprocess,time,secrets,hashlib,json,re
from pathlib import Path
os.umask(0o077)
root=Path(__file__).resolve().parents[1]
os.chdir(root);out=root/"tmp/preview";out.mkdir(exist_ok=True,parents=True,mode=0o700)
lock=(out/"lock").open("a");fcntl.flock(lock,fcntl.LOCK_EX)
state=out/"state.json";exe=root/"build/lilt"
os.environ["DISPLAY"]=":100"
def run(*cmd):
    return subprocess.run(cmd,text=True,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,timeout=4,errors="replace").stdout
def process(pid):
    p=Path(f"/proc/{pid}")
    try:
        if p.stat().st_uid!=os.getuid() or os.readlink(p/"exe").removesuffix(" (deleted)")!=str(exe):return None
        fields=(p/"stat").read_text().split(") ",1)[1].split()
        env=(p/"environ").read_bytes().split(b"\0")
        if b"DISPLAY=:100" not in env:return None
        token=next((v.split(b"=",1)[1].decode() for v in env if v.startswith(b"LILT_PREVIEW_ID=")),None)
        return {"pid":pid,"start":fields[19],"token":token}
    except (OSError,IndexError,UnicodeError):return None
def owned(s):
    info=process(s["pid"])
    return info and info["token"] and all(s.get(k)==v for k,v in info.items())
def window(pid):
    candidates=run("xwininfo","-root","-tree")
    for line in candidates.splitlines():
        m=re.search(r'^\s*(0x[\da-fA-F]+)\s+',line)
        if not m or "Lilt" not in line:continue
        wid=m[1]
        info=run("xprop","-id",wid,"_NET_WM_PID","_NET_WM_NAME","_NET_WM_WINDOW_TYPE","WM_TRANSIENT_FOR","WM_PROTOCOLS")
        if not re.search(r'_NET_WM_PID\(CARDINAL\) = '+str(pid)+r'\b',info):continue
        # GTK tooltips and dialogs can be above the browser, share its PID
        # and include Lilt in their class. Never direct a close to them.
        if not re.search(r"(?m)^_NET_WM_WINDOW_TYPE\(ATOM\) = _NET_WM_WINDOW_TYPE_NORMAL(?:,|$)",info):continue
        if re.search(r"(?m)^WM_TRANSIENT_FOR\(WINDOW\)",info):continue
        if not re.search(r"(?m)^WM_PROTOCOLS\(ATOM\).*\bWM_DELETE_WINDOW\b",info):continue
        stats=run("xwininfo","-id",wid,"-stats")
        if "Map State: IsViewable" not in stats:continue
        if "Lilt" in info:return wid,next((name for name in ("YouTube","ChatGPT","Google","Start • Lilt") if name in info),"Lilt")
    return None
def show(s):
    if not s or not owned(s):return False
    w=window(s["pid"])
    if not w:return False
    print("Lilt :100 mapped",w[0],"pid",s["pid"],"revision",s["revision"],"sha256",s["sha"][:12],"engine",s.get("helper","legacy"),"title",w[1])
    return True
mode=sys.argv[1] if len(sys.argv)>1 else "status"
if mode not in ("start","status","restart"):raise SystemExit("Use status, start or restart")
s=json.loads(state.read_text()) if state.exists() else None
if mode=="status":sys.exit(0 if show(s) else 1)
if not run("xdpyinfo").strip():raise SystemExit("Display :100 unavailable")
if "--preview-sites" not in run(str(exe),"--help"):raise SystemExit("Build lacks the verified preview entry point.")
sha=hashlib.sha256(exe.read_bytes()).hexdigest()
decoder=exe.with_name("lilt-media")
decoder_sha=hashlib.sha256(decoder.read_bytes()).hexdigest() if decoder.exists() else None
progress=exe.with_name("lilt-progress")
progress_sha=hashlib.sha256(progress.read_bytes()).hexdigest() if progress.exists() else None
parser=exe.with_name("lilt-markup")
parser_sha=hashlib.sha256(parser.read_bytes()).hexdigest() if parser.exists() else None
raster=exe.with_name("lilt-raster")
raster_sha=hashlib.sha256(raster.read_bytes()).hexdigest() if raster.exists() else None
from worker_identity import selected
# Validate the installed choice before closing the previous verified preview.
# Local JS preferences do not grant public pages any execution permission.
helper=selected(exe)
helper_sha=hashlib.sha256(helper.read_bytes()).hexdigest()
revision=run("git","rev-parse","--short","HEAD").strip()
if s and owned(s):
    if mode=="start" or (sha==s["sha"] and helper.name==s.get("helper") and helper_sha==s.get("helper_sha") and parser_sha==s.get("parser_sha") and raster_sha==s.get("raster_sha") and progress_sha==s.get("progress_sha") and decoder_sha==s.get("decoder_sha")):sys.exit(0 if show(s) else 1)
    matched=window(s["pid"])
    if not matched or not owned(s):raise SystemExit("No matching mapped preview to close")
    # Ask the exact owned X11 client to shut down through WM_DELETE_WINDOW.
    import ctypes as c
    class Data(c.Union):_fields_=[("l",c.c_long*5)]
    class Client(c.Structure):_fields_=[("type",c.c_int),("serial",c.c_ulong),("sent",c.c_int),("display",c.c_void_p),("window",c.c_ulong),("message_type",c.c_ulong),("format",c.c_int),("data",Data)]
    class Event(c.Union):_fields_=[("client",Client),("pad",c.c_long*24)]
    lib=c.CDLL("libX11.so.6")
    lib.XOpenDisplay.restype=c.c_void_p
    d=c.c_void_p(lib.XOpenDisplay(None))
    if not d:raise SystemExit("No display for window close")
    lib.XInternAtom.restype=c.c_ulong
    wid=int(matched[0],16)
    ev=Event();ev.client.type=33;ev.client.display=d;ev.client.window=wid
    ev.client.message_type=lib.XInternAtom(d,b"WM_PROTOCOLS",0)
    ev.client.format=32;ev.client.data.l[0]=lib.XInternAtom(d,b"WM_DELETE_WINDOW",0)
    if not owned(s) or not lib.XSendEvent(d,c.c_ulong(wid),0,c.c_long(0),c.byref(ev)):
        raise SystemExit("Unable to request graceful preview close")
    lib.XFlush(d);lib.XCloseDisplay(d)
    for _ in range(75):
        if not owned(s):break
        time.sleep(.1)
    if owned(s):raise SystemExit("Preview did not exit gracefully. No second instance started.")
for proc in Path("/proc").glob("[0-9]*"):
    if process(int(proc.name)):
        raise SystemExit("An existing Lilt process is running on :100. It is not managed by this tool.")
env=dict(os.environ,LILT_PREVIEW_ID=secrets.token_hex(16),NO_AT_BRIDGE="1")
with (out/"lilt.log").open("w") as log:
    child=subprocess.Popen([str(exe),"--preview-sites"],env=env,stdin=subprocess.DEVNULL,stdout=log,stderr=log,start_new_session=True)
s=process(child.pid)
if not s or s["token"]!=env["LILT_PREVIEW_ID"]:raise SystemExit("Could not verify new process")
s.update(revision=revision,sha=sha,progress_sha=progress_sha,helper=helper.name,helper_sha=helper_sha,decoder_sha=decoder_sha,raster_sha=raster_sha,parser_sha=parser_sha)
temp=out/"state.new";temp.write_text(json.dumps(s));temp.replace(state)
for _ in range(60):
    if child.poll() is not None:raise SystemExit("Lilt exited before mapping")
    if show(s):break
    time.sleep(.1)
else:raise SystemExit("No mapped Lilt window on :100")
