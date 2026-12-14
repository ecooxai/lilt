#!/usr/bin/python3
"""External laboratory technician. No network, VM, media, routing, authority
or wire access. Stimulates only the controller's verified private X window."""
from pathlib import Path
import hashlib,os,sys,subprocess,select,json,time
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from display import require,run_private,host,now,iso,Image

PKG=Path('build/isolated/capsule').resolve()
RUN=PKG/'lilt-lab'
OUT=Path('tmp/capsule-88').resolve()
CASES=('lesson','gold','movie','stream','deny','escape','reload')
def check_window(xid):
    host.display()
    require(host.xcmd('getwindowname',xid)=='Lilt | Private surface','title')
    g=dict(x.split('=',1) for x in host.xcmd('getwindowgeometry','--shell',xid).splitlines())
    require(g['WINDOW']==xid and (int(g['WIDTH']),int(g['HEIGHT']))==(800,600),'window geometry')

def snap(xid,label,want):
    check_window(xid)
    t=now()
    f=OUT/(label+'.png')
    host.host('/usr/bin/import','-silent','-window',xid,'-strip','PNG24:'+str(f))
    with Image.open(f) as im:
        require(im.size==(800,600) and hashlib.sha256(im.convert('RGB').tobytes()).hexdigest()==want,
                ('X11 readback mismatch',label))
    return dict(captured=t,file=f.name,png=hashlib.sha256(f.read_bytes()).hexdigest())

def targets(pid):
    found={}
    frontier=[pid]
    while frontier:
        k=frontier.pop()
        base=Path('/proc')/str(k)
        try:
            for name in ['lilt-lab-view','lilt-guest','lilt-bridge','lilt-origins','lilt-screen-clock','lilt-screen-player']:
                if (base/'exe').samefile(PKG/name):
                    found[name]=k
                    break
            for children in (base/'task').glob('*/children'):
                frontier.extend(map(int,children.read_text().split()))
        except PermissionError:
            # Decoder deliberately sets PR_SET_DUMPABLE=0. Do not read its
            # executable or memory. Check its kernel status and exact
            # parent, whose package identity was verified at launch.
            status=dict(line.split(':',1) for line in (base/'status').read_text().splitlines() if ':' in line)
            if status['Name'].strip()=='lilt-progress':
                require(int(status['PPid'])==found.get('lilt-screen-clock') and
                        status['Seccomp'].strip()=='2' and status['NoNewPrivs'].strip()=='1',
                        'decoder parent and isolation')
                found['decoder-child']=k
        except (FileNotFoundError,ProcessLookupError):pass
        require(len(frontier)<40,'unexpected descendants')
    return found

def run(which):
    mode='held' if which in ('escape','reload') else which
    env={key:os.environ[key] for key in ('DISPLAY','XAUTHORITY')}
    env['LANG']='C.UTF-8'
    p=subprocess.Popen([str(RUN),mode],stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,bufsize=0,env=env,cwd='/',close_fds=True)
    try:
        deadline=time.monotonic()+13
        previous=0
        owner=viewer=None
        records=[];windows=[];monitored=set()
        while select.select([p.stdout],[],[],max(0,deadline-time.monotonic()))[0]:
            line=p.stdout.readline(201)
            if not line:break
            require(len(line)<201 and line.endswith(b'\n'),'unframed progress')
            fields=line.decode('ascii').strip().split()
            print(which,*fields[:6],flush=True)
            kind=fields[0]
            n=int(fields[1])
            if kind=='MAPPED':
                require(n==previous+1 and n<=2 and (n==1 or which=='reload'),'navigation count')
                previous=n
                xid=fields[2]
                check_window(xid)
                require(owner is None or owner==xid,'window replaced on reload')
                owner=xid
                host.xcmd('windowfocus','--sync',xid)
                a=targets(p.pid)
                require('lilt-lab-view' in a and (not viewer or viewer==a['lilt-lab-view']),'same viewer')
                viewer=a['lilt-lab-view']
                host.viewer_identity(viewer,iso.executable_id(PKG/'lilt-lab-view'))
                monitored.update(a.values())
                current=dict(epoch=n,xid=hex(int(xid)),frames=[],inputs=[],isolation=False)
                windows.append(current)
            elif kind=='ISOLATED':
                require(n==previous and not current['isolation'],'isolation order')
                a=targets(p.pid);monitored.update(a.values())
                require('lilt-guest' in a,'VM absent')
                host.verify(a['lilt-guest'],PKG/'lilt-guest',iso.executable_id(PKG/'lilt-guest'))
                current['isolation']=True
            elif kind=='PAINT':
                idx,phase,pts,parts,rgb=fields[2:]
                require(n==previous and current['isolation'] and int(idx)==len(current['frames']),'paint order')
                row=dict(sequence=int(idx),state=phase,pts=int(pts),parts=int(parts),rgb=rgb)
                if (which=='stream' and (phase=='ready' or phase=='playing')) or which in ('lesson','gold') and phase=='ready':
                    row.update(snap(xid,which+'-'+idx,rgb))
                current['frames'].append(row)
            elif kind=='ARMED':
                require(n==previous and fields[2]==xid and len(current['frames'])==1,'input order')
                x,y=(559,509) if mode in ('lesson','gold') else (400,276)
                host.xcmd('mousemove','--window',xid,str(x),str(y),'mousedown','1','mouseup','1')
                current['inputs'].append([x,y])
            elif kind=='HELD':
                require(mode=='held' and n==previous==1 and fields[2]==xid,'unexpected stall')
                a=targets(p.pid)
                require({'lilt-lab-view','lilt-guest','lilt-bridge','lilt-origins','lilt-screen-clock','decoder-child'}<=set(a),('missing role',sorted(a)))
                monitored.update(a.values())
                key='F5' if which=='reload' else 'Escape'
                host.xcmd('key','--delay','2',key)
                current['inputs'].append(key)
            elif kind=='CANCEL':
                require(n==previous and int(fields[2])=={'deny':0,'escape':5,'reload':4}[which],'cancel')
                current['cancel_us']=int(fields[3])
                require(0<current['cancel_us']<500000,'cancel deadline')
            elif kind=='MUTED':
                require(n==previous and fields[2:]==['24064','7','6128'],'sample timing')
                current['muted']=list(map(int,fields[2:]))
            elif kind=='TLS':
                require(n==previous and 'requests' not in current,'TLS accounting')
                current['requests']=int(fields[2])
            elif kind=='BLANK':
                require(n==1 and which=='reload' and 'cancel_us' in current,'blanking order')
            elif kind=='BOOTSTRAPS':
                require(n==previous+1 and int(fields[2])<=n*2,'auxiliary launcher count')
            elif kind=='REAPED':
                require(n==previous and int(fields[2])==len(current['frames']),'terminal count')
            else:raise RuntimeError(('controller did not complete',fields))
            records.append(kind)
        require(p.wait(timeout=.5)==0 and records[-1]=='REAPED' and not p.stderr.read(2),'controller shutdown')
        for pid in monitored:host.gone(pid)
        require(len(windows)==(2 if which=='reload' else 1),'sessions')
        for i,row in enumerate(windows):
            frames=row['frames']
            actual=[f['state'] for f in frames]
            if mode in ('lesson','gold'):
                states=['ready','data'];requests=3
            elif mode=='deny':
                states=['ready','playing','blocked'];requests=7
            elif mode=='held' and i==0:
                states=['ready','playing'];requests=7
            else:
                states=['ready']+['playing']*4+['ended'];requests=8
                require([f['pts'] for f in frames[1:]]==[0,250000,500000,750000,1000000],'frame times')
                require(len(set(f['rgb'] for f in frames[1:5]))==4,'frame diversity')
                require(('muted' in row)==(mode!='movie'),'correct audiovisual route')
            require(actual==states and row['requests']==requests,'session results')
            if mode not in ('lesson','gold'):
                require(frames[1]['parts']==(6 if mode=='movie' else 4),'pre-EOF prefix')
        return dict(case=which,windows=windows,confirmed_shutdown=True)
    finally:
        if p.poll() is None:
            p.terminate()
            try:p.wait(timeout=1)
            except subprocess.TimeoutExpired:p.kill();p.wait(timeout=1)
        p.stdout.close();p.stderr.close()

def main():
    OUT.mkdir(exist_ok=True)
    images=lambda:{p.name:iso.executable_id(p) for p in PKG.iterdir()}
    expected=images()
    require(len(expected)==11,'unexpected package')
    runs=[]
    for case in CASES:
        runs.append(run(case))
        require(images()==expected,'package changed')
    data=dict(utc=now(),runs=runs,images=expected,bytes=sum(p.stat().st_size for p in PKG.iterdir()),
        scope='Lilt experimental Linux C capsule. Private ephemeral loopback HTTPS, pinned local data only. Not live-site use, daily browser, continuous video, A/V sync or hardware.')
    (OUT/'result.json').write_text(json.dumps(data,indent=2)+'\n')
    rows=[r for c in runs for r in c['windows']]
    print('PASS',len(runs),'profiles',len(rows),'documents',sum(len(r['frames']) for r in rows),
          'paints',sum(r['requests'] for r in rows),'private TLS requests, all reaped',flush=True)
if __name__=='__main__':run_private(__file__,main)
