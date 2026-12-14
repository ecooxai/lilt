"""A fresh private X server, fixed-size C display and authenticated test stream.
Never reuses the user's desktop. Brokers retain pipe ownership. No side
channels carrying environment data, filenames or site strings to the guest.
"""
from contextlib import contextmanager
from pathlib import Path
import json,os,secrets,select,struct,subprocess,sys,tempfile,time
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
import view as host
from view import put,get,exit_ok,gone,child,require,sha,iso,now

UI=Path('build/lilt-screen-viewer').resolve()
TITLE='Lilt | Private surface'
CMD=struct.Struct('=QQ8I')
VERSION,MAX=0x10002,10
GEOMETRY=(800,600,2400,1440000)
INIT,MAPPED,FRAME,PAINTED,PROMPT,ARMED,ACTION,END,TIMING,FETCH,RESPONSE,DONE=range(1,13)
TAP,HIDE,SHOW,RELOAD,STOP=1,2,3,4,5

def run_private(file,main):
    if len(sys.argv)==1:
        with tempfile.TemporaryDirectory(dir='tmp') as home:
            cmd=['/usr/bin/xvfb-run','-a','-n','270','-s',
                 '-screen 0 1000x800x24 -nolisten tcp -extension MIT-SHM',
                 '/usr/bin/python3','-B','-O',str(Path(file).resolve()),'--checked-xvfb']
            subprocess.run(cmd,check=True,timeout=35,
                           env={'PATH':'/usr/bin:/bin','LANG':'C.UTF-8','HOME':str(Path(home).resolve()),
                                'PYTHONPATH':str(Path(Image.__file__).resolve().parents[1])})
    else:
        require(sys.argv[1:]==['--checked-xvfb'],'private Xvfb only')
        host.display()
        main()

class Surface:
    def __init__(self,ui,proof,digest):
        self.p=ui
        self.proof=proof
        self.due=time.monotonic()+9
        self.frames=[]
        self.inputs=[]
        self.key,self.doc,self.generation=[secrets.randbits(bits) or 1 for bits in (64,64,32)]
        self.hidden=False
        self.sent=False
        put(ui,self.rec(INIT,0,*GEOMETRY),self.due)
        message=get(ui,CMD.size,self.due)
        self.xid=CMD.unpack(message)[6]
        require(self.xid>0 and message==self.rec(MAPPED,0,self.xid,800,600,MAX),'boot')
        self.uid=host.worker(ui.pid,UI)
        host.viewer_identity(self.uid,digest)
        require(str(self.xid) in host.xcmd('search','--onlyvisible','--name',
                '^Lilt [|] Private surface$').splitlines(),'not mapped')
        host.xcmd('windowfocus','--sync',str(self.xid))

    def rec(self,kind,index,a=0,b=0,c=0,d=0):
        return CMD.pack(self.key,self.doc,VERSION,kind,self.generation,index,a,b,c,d)

    def capture(self,path,expected):
        host.display()
        xid=str(self.xid)
        require(host.xcmd('getwindowname',xid)==TITLE,'window identity')
        g=dict(row.split('=',1) for row in host.xcmd('getwindowgeometry','--shell',xid).splitlines())
        require(g['WINDOW']==xid and (int(g['WIDTH']),int(g['HEIGHT']))==GEOMETRY[:2],'geometry')
        stamp=now()
        host.host('/usr/bin/import','-silent','-window',xid,'-strip','PNG24:'+str(path))
        with Image.open(path) as image:
            require(image.size==GEOMETRY[:2],'native window size')
            require(image.convert('RGB').tobytes()==expected,'window differs from supplied frame')
        return dict(captured=stamp,file=path.name,png=sha(path.read_bytes()))

    def present(self,header,pixels,label=None):
        n=len(self.frames)
        require(n<MAX and header==self.rec(FRAME,n,*GEOMETRY) and len(pixels)==GEOMETRY[-1],
                'frame identity, order or geometry')
        put(self.p,header,self.due)
        put(self.p,pixels,self.due)
        ack=get(self.p,CMD.size,self.due)
        require(ack==self.rec(PAINTED,n,*GEOMETRY),'native acknowledgment')
        report=dict(phase=n,acknowledged=now(),rgb=sha(pixels))
        if label is not None:report.update(self.capture(self.proof/(label+'.png'),pixels))
        self.frames.append(report)
        self.sent=False
        return ack

    def tap(self,x,y):
        host.xcmd('mousemove','--window',str(self.xid),str(x),str(y),'mousedown','1','mouseup','1')

    def input(self,kind,x=0,y=0,check_hidden=False):
        n=len(self.frames)
        require(0<n<MAX and not self.sent,'no input credit')
        put(self.p,self.rec(PROMPT,n),self.due)
        require(get(self.p,CMD.size,self.due)==self.rec(ARMED,n,int(self.hidden)),'arm')
        if check_hidden:
            require(self.hidden and kind==SHOW,'not suspended')
            self.tap(400,300)
            require(not select.select([self.p.stdout],[],[],.03)[0],'tap while hidden')
        if kind==TAP:
            require(not self.hidden and 0<=x<800 and 0<=y<600,'invalid tap')
            self.tap(x,y)
        elif kind in (RELOAD,STOP):
            require(not self.hidden and not (x or y),'inactive view')
            host.xcmd('key','--delay','2','F5' if kind==RELOAD else 'Escape')
        else:
            require(kind==(SHOW if self.hidden else HIDE) and not (x or y),'lifecycle')
            host.xcmd('key','--delay','2','F7' if kind==HIDE else 'F8')
            self.hidden=kind==HIDE
        event=get(self.p,CMD.size,self.due)
        require(event==self.rec(ACTION,n,kind,x,y),'unexpected X event')
        self.sent=True
        self.inputs.append(dict(step=n,kind=kind,x=x,y=y))
        return event

    def reload(self):
        require(self.p.poll() is None and self.inputs and self.inputs[-1]['kind']==RELOAD,
                'only the native reload action can rekey this surface')
        old=(self.key,self.doc)
        self.key,self.doc=secrets.randbits(64),secrets.randbits(64)
        require(old[0]!=self.key and old[1]!=self.doc and self.key and self.doc,'identity reuse')
        self.generation=(self.generation%0xffffffff)+1
        self.frames=[];self.inputs=[]
        self.sent=self.hidden=False
        self.due=time.monotonic()+5
        put(self.p,self.rec(INIT,0,*GEOMETRY),self.due)
        require(get(self.p,CMD.size,self.due)==self.rec(PAINTED,0,*GEOMETRY),'old pixels retained')
        require(get(self.p,CMD.size,self.due)==self.rec(MAPPED,0,self.xid,800,600,MAX),'window changed')
        require(self.uid==host.worker(self.p.pid,UI),'viewer process replaced')

    def finish(self,rc=0):
        if not rc:put(self.p,self.rec(END,len(self.frames)),self.due)
        exit_ok(self.p,rc,self.due)
        gone(self.uid)
        return dict(xid=hex(self.xid),mapped=True,frames=self.frames,inputs=self.inputs,reaped=True)

@contextmanager
def surface(proof,digest):
    args=host.viewer_cmd()
    args[args.index(str(host.GUI))]=str(UI)
    with child(args) as p:
        view=Surface(p,proof,digest)
        yield view
        require(p.poll()!=None,'must verify exit before releasing viewer')
