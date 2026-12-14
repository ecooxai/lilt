"""Read only the test application's synthetic pixels on a private nested X server."""
import os, time, signal
from pathlib import Path
from subprocess import Popen,run,PIPE,DEVNULL,TimeoutExpired
import ctypes as C
lib=C.CDLL("libX11.so.6")
def xcall(name,ret,*args):
    fn=getattr(lib,name)
    fn.argtypes=args
    fn.restype=ret
    return fn
ptr,num,u=C.c_void_p,C.c_int,C.c_ulong
display=xcall("XOpenDisplay",ptr,C.c_char_p)
image=xcall("XGetImage",ptr,ptr,u,num,num,C.c_uint,C.c_uint,u,num)
pixel=xcall("XGetPixel",u,ptr,num,num)
close_image=xcall("XDestroyImage",num,ptr)
close=xcall("XCloseDisplay",num,ptr)
def strip(wid,h):
    d=display(b':119')
    require(d,'private display')
    try:
        raw=image(d,int(wid),100,0,1,h,~0,2)
        require(raw,'app image unavailable')
        try:return [pixel(raw,0,row)&0xffffff for row in range(h)]
        finally:close_image(raw)
    finally:close(d)

def require(answer,what):
    if not answer:raise RuntimeError(what)

def read(*cmd):
    return run(cmd,stdout=PIPE,stderr=DEVNULL,text=True,timeout=2).stdout

def host_check():
    require(Path.cwd()==Path('/app') and os.environ.get('DISPLAY')==':119','isolated runner only')
    require(not Path('/dev/dri').exists() and not any(Path('/dev').glob('nvidia*')),'GPU device visible')
    require(not (Path('/tmp/no-icd')).exists(),'dummy ICD must not exist')
    require(os.environ['VK_DRIVER_FILES']=='/tmp/no-icd' and os.environ['GDK_GL']=='disable','graphics environment')
    info=read('xdpyinfo')
    require('1280x900' in info and 'GLX' not in info and 'DRI3' not in info,'Xvfb graphics extensions')
    print('No /dev/dri or NVIDIA devices; private Xvfb without GLX/DRI3; no Vulkan ICD',flush=True)

def launch(mode,vm=None):
    page=Path('/tmp/cpu-only.html')
    page.write_text('<!doctype html><title>CPU test image</title><body style="margin:0">'
                    '<div style="height:96px;background:#1267dc"></div>'
                    '<div style="height:80px;background:#ec735a"></div></body>')
    if vm:
        # The window title appears only after the selected engine runs the
        # local program, never on the static fallback or the wrong worker.
        mode=[*mode,"--enable-local-scripts","--js-engine",vm]
        kind="object" if vm=="v8" else "undefined"
        program=f'<script>if(typeof Intl==="{kind}")document.title="CPU test image"</script>'
        page.write_text(page.read_text().replace("CPU test image","Waiting").replace("</body>",program+"</body>"))
    with open('/tmp/run.log','w+') as log:
        child=Popen(['/app/build/lilt',*mode,str(page)],stdin=DEVNULL,stdout=log,stderr=log)
        try:
            start=time.monotonic()
            wid=None;previous=None
            while time.monotonic()-start<6:
                require(child.poll() is None,'unexpected app exit')
                if not wid:
                    ids=read('xdotool','search','--onlyvisible','--all','--pid',str(child.pid),'--name','CPU test image').split()
                    if len(ids)!=1:time.sleep(.08);continue
                    wid=ids[0]
                geometry=read('xdotool','getwindowgeometry','--shell',wid)
                rect={k:int(v) for k,v in (l.split('=') for l in geometry.splitlines()) if k in ('X','Y','WIDTH','HEIGHT')}
                if len(rect)!=4:time.sleep(.08);continue
                x,y,w,h=(rect[k] for k in ('X','Y','WIDTH','HEIGHT'))
                require(0<=x<1280 and 0<=y<900 and x+w<=1280 and y+h<=900,'window geometry')
                px=strip(wid,h)
                first=0x1267dc;second=0xec735a
                if first in px:
                    top=px.index(first)
                    pattern=px[top:top+176]
                    if pattern==[first]*96+[second]*80:
                        if previous==pattern:break
                        previous=pattern
                time.sleep(.09)
            else:raise RuntimeError('two consecutive full-color frames were not visible')
            require(child.poll() is None,'page did not stay live')
            print('PASS',mode or ['default'],'mapped',w,h,'two consecutive exact 96+80 color rows',flush=True)
            return pattern
        finally:
            if child.poll() is None:child.send_signal(signal.SIGTERM)
            try:child.wait(timeout=2)
            except TimeoutExpired:child.kill();child.wait();raise
            log.seek(0)
            errors=log.read(1024)
            if 'CRITICAL' in errors or child.returncode not in (0,-signal.SIGTERM):raise RuntimeError(errors[:250])

if __name__=='__main__':
    host_check()
    require(launch([])==launch(['--gpu'])==launch(['--cpu']),'pixel mismatch')
    if os.environ.get("LILT_CPU_TEST_VM")=="both":
        for vm in ("quickjs","v8"):
            require(launch([],vm)==launch(["--cpu"],vm),"scripted CPU pixel mismatch")
    p=run(['/app/build/gui-test' ],env={**os.environ,'LILT_REQUIRE_CAIRO':'1'},timeout=20,
          stdout=PIPE,stderr=PIPE,text=True)
    require(p.returncode==0 and 'CPU fallback:' in p.stdout and 'step=14 ' in p.stdout,
            (p.returncode,p.stdout[-360:],p.stderr[-360:]))
    print('PASS 15-step Cairo UI, GL initialization failed as expected, tabs/reload/history/find remained live')
