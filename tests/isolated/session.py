#!/usr/bin/python3
"""Offline isolated session proof. No command-line inputs, URL or device."""
from datetime import datetime,timezone
from pathlib import Path
import hashlib,json,os,struct,subprocess,sys,tempfile
from PIL import Image,ImageChops
from box import invocation,iso,probe,require
import session_fixture as fixture

BINARY=Path('build/isolated/session/lilt-bundle').resolve()
CLEAN=Path('build/isolated/clean').resolve()
CLI=Path('build/lilt').resolve()
FACTS=Path('tmp/sealed-session')
PACKET='7348064b8799a1664193125a4655b86fbc09894161689d8877bf7b7101627c16'
REFERENCE=[
    ('9657d2ede62880077efe92ea8465b2232b61caf191331d0e2622f20e28f22e59',["ffffff","ffffff","23304f","3b4a63","ffd39d","2f3e5f"]),
    ('d7d7f816b82e858c9158f40a72fbe992bf77e52627679bff8c75014bdfe4817f',["ffffff","ffffff","23304f","ffb084","ffd39d","2f3e5f"]),
    ('741bfaca7f018dec7a02d2df7a625ddf8f89addd5ea1a11bf72199bd72ccae3f',["11544a","f0f4f4","fff4b6","a3f1df","a3f1df","ffeccd"]),
    ('3ba5978cf3895c8336a037043fdce59977939fa84ff7ab9c6ea18bc7679077f4',["11544a","f0f4f4","23304f","3b4a63","9bacd3","2f3e5f"]),
    ('e0f1f6e7b60ed1065e623b67d22d9c67a789e1833badecce4f8c332d6ddc42db',["ffffff","ffffff","23304f","ba9aff","ffd39d","2f3e5f"]),
]
POINTS=[(640,503),(640,510),(560,175),(120,510),(85,509),(283,277)]
def sha(b):return hashlib.sha256(b).hexdigest()

def reference_frames():
    # These are CLI reproductions of the five expected states, not
    # screenshots of an actual network service or of anyone's desktop.
    images=[]
    for (name,checked),(rgb,colors) in zip(fixture.STATES,REFERENCE,strict=True):
        with tempfile.TemporaryDirectory(dir=FACTS) as work:
            tmp=Path(work).resolve()
            source=tmp/'reference.html';source.write_bytes(fixture.state(name,checked))
            png=tmp/'state.png'
            args=[str(CLI),'--cpu','--js-engine','quickjs','--width','800','--height','600',
                  '--dump','--screenshot',str(png),str(source)]
            env={'PATH':'/usr/bin:/bin','LANG':'C.UTF-8','HOME':str(tmp)}
            data=subprocess.run(args,env=env,capture_output=True,timeout=5,check=True,text=True).stdout
            require('scripts=0 errors=0' in data and 'truncated=0' in data,'no-script reference')
            image=Image.open(png).convert('RGB')
            require(image.size==(800,600) and sha(image.tobytes())==rgb,'pinned RGB for '+name)
            require([bytes(image.getpixel(p)).hex() for p in POINTS]==colors,'pixel samples for '+name)
            images.append(image)
            os.replace(png,FACTS/((name or 'before')+'.png'))
    order=[0,1,2,3,2,4,2]
    changes=[]
    for a,b in zip(order,order[1:]):
        r,g,bl=ImageChops.difference(images[a],images[b]).split()
        count=sum(ImageChops.lighter(ImageChops.lighter(r,g),bl).histogram()[1:])
        require(count>=100,(a,b,'no visible change'))
        changes.append(count)
    return changes

def run():
    require(len(sys.argv)==1,'offline session only')
    FACTS.mkdir(exist_ok=True,parents=True)
    originals={path:iso.executable_id(path) for path in [CLI,CLEAN,BINARY]}
    def verified():
        require(all(iso.executable_id(path)==digest for path,digest in originals.items()),'changed binary')
    cmd=invocation(BINARY)
    header=fixture.HEADER
    source=fixture.PAYLOAD
    require(len(source)==6855 and sha(source)==PACKET,'unknown input')
    changes=reference_frames()
    def execute(data):
        verified()
        out=probe(BINARY,cmd,originals[BINARY],data)
        verified()
        return out
    refused={}
    for key,before,after in [('origin',b'/lesson',b'/manual'),('source',b'/controller.js',b'/controller.xx'),
                  ('nonce',b'Qmx1ZQ==',b'WHh4eA=='),('schedule',b' defer ',b' async '),
                  ('handler',b'Revisited',b'Unvisited'),('style',b'#ffb084',b'#ffb085'),
                  ('consumer',b'PanelModel',b'ModelPanel')]:
        require(before in source and len(before)==len(after),(key,'bad control'))
        result=execute(header+source.replace(before,after,1))
        require(result==(2,)+(0,)*22,(key,result))
        refused[key]='rejected before parsing'
    result=execute(header[:-4]+struct.pack('=I',1)+source)
    require(result==(2,)+(0,)*22,'asset count')
    refused['asset count']='rejected before parsing'
    accepted=[]
    for turn in range(2):
        result=execute(header+source)
        require(result[:10]==(0,2,2,0,0,0,31,2,0,0) and
                1<=result[10]<=result[14]<=256 and result[11:14]==(0,0,0) and not any(result[15:]),
                ('sealed actions',turn,result))
        accepted.append(result)
    require(accepted[0]==accepted[1],'unstable second session')
    report=dict(utc=datetime.now(timezone.utc).isoformat(),packet_sha256=PACKET,
        binaries={str(p.relative_to(Path.cwd())):digest for p,digest in originals.items()},
        surfaces=REFERENCE,states=['before','idle','ready','dim','ready','back','ready'],
        changes=changes,refused=refused,repeats=accepted,
        actions=['check','hide','show','uncheck','check'],
        scope='Offline controls only, fixed two-source transcript, five in-memory actions. CLI stills are independently rendered expectations, not a live application or decoded media.')
    (FACTS/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS 2 sealed sessions x 5 native actions, 7 surfaces each, 8 altered packets denied; changed pixels',changes)
if __name__=='__main__':run()
