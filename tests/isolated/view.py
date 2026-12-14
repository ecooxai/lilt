#!/usr/bin/python3
"""Display a pinned offline application in an isolated viewer under a new Xvfb.
No site mode, input paths, DISPLAY reuse, application profile or real devices.
"""
from contextlib import contextmanager
from datetime import datetime,timezone
from pathlib import Path
import hashlib,json,os,re,secrets,select,stat,struct,subprocess,sys,tempfile,time
from PIL import Image
from box import invocation,iso,require,verify,worker
from session import REFERENCE,PACKET,POINTS,sha
import session_fixture as fixture

ROOT=Path('build/isolated').resolve()
GUI=ROOT/'visible/lilt-view'
GUEST=ROOT/'visible/lilt-screen'
CLEAN=ROOT/'clean'
PROOF=Path('tmp/gtk-proof').resolve()
WIDTH,HEIGHT,RGB,N=800,600,1440000,6
ORDER=(1,2,3,2,4,2)
NAMES=('waiting','selected','suspended','resumed','returned','revisited')
CMD=struct.Struct('=IIQIIII')
SCHEMA=0x10001
START,FRAME,ACTION=0x53544131,0x46524131,0x41435431
CONNECT,ACK,END,FOCUS=0x434f4e31,0x41434b31,0x454e4431,0x464f4331
TAP,HIDE,SHOW=1,2,3

def record(kind,token,n=0,a=0,b=0,c=0):
    return CMD.pack(kind,SCHEMA,token,n,a,b,c)

def put(p,data,due):
    payload=memoryview(data)
    while payload:
        require(select.select([],[p.stdin],[],max(0,due-time.monotonic()))[1],'send timeout')
        n=os.write(p.stdin.fileno(),payload[:65536])
        require(n>0,'pipe closed')
        payload=payload[n:]

def get(p,n,due):
    data=iso.take(p,n,due)
    require(len(data)==n,('short response',n,len(data),p.poll()))
    return data

def exit_ok(p,rc,due):
    p.stdin.close()
    require(not iso.take(p,1,due),'unframed output')
    require(p.wait(timeout=max(.05,due-time.monotonic()))==rc,('exit status',p.returncode))

def gone(pid):
    if not pid:return
    end=time.monotonic()+.4
    path=Path('/proc')/str(pid)
    while path.exists() and time.monotonic()<end:time.sleep(.005)
    require(not path.exists(),'helper still alive')

@contextmanager
def child(argv):
    p=subprocess.Popen(argv,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                       bufsize=0,env={},cwd='/',close_fds=True)
    os.set_blocking(p.stdin.fileno(),False)
    try:yield p
    finally:
        if p.poll() is None:p.kill()
        p.wait(timeout=1)
        p.stdin.close()
        p.stdout.close()
        if p.returncode and any(str(GUI)==x for x in argv):
            # Trusted display binary: only local GTK startup diagnostics.
            for line in p.stderr.read(1024).decode('utf-8','replace').splitlines():
                if ('Gtk-' in line or 'bwrap:' in line or 'loader:' in line) and 'cookie' not in line:
                    print('private viewer:',line[:130],flush=True)
        p.stderr.close()

def display():
    d=os.environ.get('DISPLAY','')
    require(re.fullmatch(':[0-9]{3}',d) and int(d[1:])>=250,'new private Xvfb required')
    auth=Path(os.environ['XAUTHORITY']).resolve()
    require(auth.parent.name.startswith('xvfb-run.') and auth.name=='Xauthority' and
            auth.stat().st_uid==os.geteuid() and not auth.stat().st_mode&0o077,'private X auth')
    lock=Path('/tmp/.X'+d[1:]+'-lock')
    proc=Path('/proc')/str(int(lock.read_text()))
    params=(proc/'cmdline').read_bytes().decode().split(chr(0))
    require((proc/'exe').resolve()==Path('/usr/bin/Xvfb') and proc.stat().st_uid==os.geteuid() and
            d in params and '-auth' in params and params[params.index('-auth')+1]==str(auth)
            and '-nolisten' in params and 'tcp' in params and 'MIT-SHM' in params,'unexpected X server')
    socket=Path('/tmp/.X11-unix/X'+d[1:])
    require(stat.S_ISSOCK(socket.stat().st_mode) and socket.stat().st_uid==os.geteuid(),'socket identity')
    return d,auth,socket

def viewer_cmd():
    d,auth,sock=display()
    args=['/usr/bin/bwrap','--unshare-all','--clearenv','--die-with-parent','--new-session',
          '--cap-drop','ALL','--ro-bind',str(GUI),'/viewer','--tmpfs','/tmp',
          '--dir','/tmp/home','--dir','/tmp/.X11-unix','--ro-bind',str(sock),str(sock),
          '--ro-bind',str(auth),'/cookie']
    for p in ['/lib','/lib64','/usr/lib','/usr/share/glib-2.0','/usr/share/X11','/usr/share/icons',
              '/usr/share/fonts','/etc/fonts']:
        if Path(p).is_dir():args+=['--ro-bind',p,p]
    for k,v in dict(DISPLAY=d,XAUTHORITY='/cookie',HOME='/tmp/home',LANG='C.UTF-8',NO_AT_BRIDGE='1',
                    GDK_BACKEND='x11',GDK_GL='disable',GDK_SCALE='1',GTK_CSD='0',GTK_USE_PORTAL='0',
                    GTK_THEME='Adwaita',GSETTINGS_BACKEND='memory').items():
        args+=['--setenv',k,v]
    return args+['--remount-ro','/','--','/viewer']

def viewer_identity(pid,digest):
    p=Path('/proc')/str(pid)
    for space in ('user','net','mnt','pid','ipc','uts'):
        require(os.readlink(p/'ns'/space)!=os.readlink(Path('/proc/self/ns')/space),'viewer namespace '+space)
    root=p/'root'
    require(iso.executable_id(p/'exe')==digest,'viewer image changed')
    require({f.name for f in root.iterdir()}<={'tmp','usr','lib','lib64','etc','viewer','cookie'} and
            not (root/'dev').exists() and not (root/'home').exists(),'private viewer root')
    require([f.name for f in (root/'tmp/.X11-unix').iterdir()]==[display()[-1].name],'wrong X socket')
    net=(p/'net'/'dev').read_text().splitlines()[2:]
    require(len(net)==1 and net[0].strip().startswith('lo:') and
            not any(int(x) for x in net[0].split(':',1)[1].split()),'viewer network')

def host(*args):
    p=subprocess.run(args,text=True,timeout=1.5,capture_output=True)
    require(p.returncode==0,('X operation failed',args[0],p.returncode))
    return p.stdout.strip()

def xcmd(*args):
    return host('/usr/bin/xdotool',*args)

def now():return datetime.now(timezone.utc).isoformat()

def grab(xid,n,suffix):
    # No desktop or root capture. Verify native window ownership and geometry
    # on the dedicated display immediately before each capture.
    display()
    require(xcmd('getwindowname',str(xid))=='Lilt | Offline session','window identity')
    geometry=dict(row.split('=',1) for row in xcmd('getwindowgeometry','--shell',str(xid)).splitlines())
    require(int(geometry['WINDOW'])==xid and int(geometry['WIDTH'])==WIDTH and
            int(geometry['HEIGHT'])==HEIGHT,'window size')
    stamp=now()
    file=PROOF/(str(n)+'-'+NAMES[n]+suffix+'.png')
    host('/usr/bin/import','-silent','-window',str(xid),'-strip','PNG24:'+str(file))
    image=Image.open(file).convert('RGB')
    digest=sha(image.tobytes())
    target,samples=REFERENCE[ORDER[n]]
    require(image.size==(WIDTH,HEIGHT) and digest==target,('window pixels',n,digest))
    require([bytes(image.getpixel(pt)).hex() for pt in POINTS]==samples,'window control points')
    return dict(step=n,name=NAMES[n],captured=stamp,file=file.name,rgb=digest,png=sha(file.read_bytes()))

def deliver(g,u,token,n,due):
    header=get(g,CMD.size,due)
    require(header==record(FRAME,token,n,WIDTH,HEIGHT,RGB),'frame identity, order or geometry')
    data=get(g,RGB,due)
    require(sha(data)==REFERENCE[ORDER[n]][0],'frame approval')
    put(u,header,due);put(u,data,due)
    require(get(u,CMD.size,due)==record(ACK,token,n,WIDTH,HEIGHT,RGB),'visible acknowledgement')

def action(u,xid,n,token,due):
    if n in (2,3):
        xcmd('key','--delay','2','F7' if n==2 else 'F8')
        expected=record(ACTION,token,n,HIDE if n==2 else SHOW)
    else:
        xcmd('mousemove','--window',str(xid),'640','509','mousedown','1','mouseup','1')
        expected=record(ACTION,token,n,TAP,640,509)
    data=get(u,CMD.size,due)
    require(data==expected,'unexpected native action')
    return data

def fresh_guest(g,sha256,due):
    ready=struct.unpack('=4I',get(g,16,due))
    require(ready==(iso.READY[0],SCHEMA,len(fixture.PAYLOAD),96),'renderer startup')
    pid=worker(g.pid,GUEST)
    verify(pid,GUEST,sha256)
    return pid

def fresh_viewer(u,token,sha256,due):
    put(u,record(CONNECT,token,0,WIDTH,HEIGHT,N),due)
    ready=CMD.unpack(get(u,CMD.size,due))
    xid=ready[4]
    require(xid>0 and ready==(FOCUS,SCHEMA,token,0,xid,WIDTH,HEIGHT),'viewer startup')
    pid=worker(u.pid,GUI)
    viewer_identity(pid,sha256)
    require(str(xid) in xcmd('search','--onlyvisible','--name','^Lilt [|] Offline session$').splitlines(),'not mapped')
    xcmd('windowfocus','--sync',str(xid))
    return pid,xid

def start(token):
    return record(START,token,0,5,len(fixture.PAYLOAD),2)+fixture.PAYLOAD

def main_session(args,view,tags,suffix=''):
    token=secrets.randbits(64) or 1
    trace=[]
    with child(view) as ui:
        uid,xid=fresh_viewer(ui,token,tags[GUI],time.monotonic()+4)
        with child(args) as renderer:
            due=time.monotonic()+3.8
            pid=fresh_guest(renderer,tags[GUEST],due)
            put(renderer,start(token),due)
            for n in range(N):
                deliver(renderer,ui,token,n,due)
                trace.append(grab(xid,n,suffix))
                if n==0:
                    # A real off-target tap is inert. It must not advance a frame.
                    xcmd('mousemove','--window',str(xid),'600','509','mousedown','1','mouseup','1')
                    require(not select.select([ui.stdout],[],[],.035)[0],'unexpected action for a miss')
                if n+1<N:put(renderer,action(ui,xid,n+1,token,due),due)
            renderer.stdin.close()
            result=struct.unpack('=24I',get(renderer,96,due))
            require(result==(iso.DONE,0,2,2,0,0,0,31,2,0,0,1,0,0,0,41)+(0,)*8,'session commit')
            exit_ok(renderer,0,due)
            gone(pid)
        put(ui,record(END,token,N),due)
        exit_ok(ui,0,due)
        gone(uid)
    return dict(frames=trace,actions=['checkbox','F7','F8','checkbox','checkbox'],
                ignored=['off-target tap'],mapped=True,xid=hex(xid),reaped=True)

def controls(args,view,tags):
    token=secrets.randbits(64) or 1
    cases=[]
    for name in ('wrong-packet','wrong-token','wrong-step','close-early'):
        with child(args) as g:
            due=time.monotonic()+4
            pid=fresh_guest(g,tags[GUEST],due)
            packet=start(token)
            if name=='wrong-packet':
                put(g,packet.replace(b'Revisited',b'Unvisited',1),due)
            else:
                put(g,packet,due)
                require(get(g,CMD.size,due)==record(FRAME,token,0,WIDTH,HEIGHT,RGB),'control header')
                require(sha(get(g,RGB,due))==REFERENCE[1][0],'control pixels')
                if name!='close-early':
                    put(g,record(ACTION,token^1 if name=='wrong-token' else token,
                                 2 if name=='wrong-step' else 1,TAP,640,509),due)
            exit_ok(g,8,due);gone(pid)
            cases.append(name)
    for name in ('wrong-size','wrong-surface'):
        with child(view) as u:
            due=time.monotonic()+4
            uid,_=fresh_viewer(u,token,tags[GUI],due)
            put(u,record(FRAME,token,0,WIDTH,HEIGHT,RGB-3 if name=='wrong-size' else RGB),due)
            if name=='wrong-surface':put(u,bytes(RGB),due)
            exit_ok(u,6,due);gone(uid)
            cases.append(name)
    return cases

def run():
    display()
    PROOF.mkdir(exist_ok=True,parents=True)
    require(sha(fixture.PAYLOAD)==PACKET and len(fixture.PAYLOAD)==6855,'fixture digest')
    pins=lambda:{f:iso.executable_id(f) for f in [GUI,GUEST,CLEAN]}
    tags=pins()
    args=invocation(GUEST);view=viewer_cmd()
    first=main_session(args,view,tags)
    require(tags==pins(),'binaries changed')
    refused=controls(args,view,tags)
    require(tags==pins(),'binaries changed')
    second=main_session(args,view,tags,'-repeat')
    require(tags==pins(),'binaries changed')
    result=dict(utc=now(),packet=PACKET,rejected=refused,
                binaries={str(path.relative_to(Path.cwd())):s for path,s in tags.items()},
                runs=[first,second],pixels_per_run=WIDTH*HEIGHT*N,
                scope='Original GTK X11 window captures, pinned offline CSS/DOM app only. QuickJS in a separate disconnected process. No site, media, hardware or network activity.')
    (PROOF/'report.json').write_text(json.dumps(result,indent=2)+'\n')
    print('PASS two mapped GTK windows; 12 exact current-window RGB captures; ten native inputs, two ignored taps,',len(refused),'denials, all reaped')

if __name__=='__main__':
    if len(sys.argv)==1:
        with tempfile.TemporaryDirectory(dir='tmp') as home:
            command=['/usr/bin/xvfb-run','-a','-n','270','-s',
                     '-screen 0 1000x800x24 -nolisten tcp -extension MIT-SHM',
                     '/usr/bin/python3','-B','-O',str(Path(__file__).resolve()),'--checked-xvfb']
            subprocess.run(command,check=True,timeout=23,
                           env={'PATH':'/usr/bin:/bin','LANG':'C.UTF-8','HOME':str(Path(home).resolve()),
                                'PYTHONPATH':str(Path(Image.__file__).resolve().parents[1])})
    else:
        require(sys.argv[1:]==['--checked-xvfb'],'private generated display only')
        run()
