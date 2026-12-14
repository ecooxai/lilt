#!/usr/bin/python3
"""Synthetic, CPU-only examples of the isolated image handoff."""
from pathlib import Path
from PIL import Image
import select
import shutil
import struct
import subprocess
import tempfile

HOME=Path.cwd()
ABI=0x4c525301
DECODER=HOME/'build/lilt-raster'
HOST=HOME/'build/lilt'

def isolated(path, kind, allowance=4000000, allowed=True):
    raw=path.read_bytes()
    with subprocess.Popen([DECODER],cwd='/',env={'LANG':'C','TZ':'UTC'},
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL) as p:
        assert select.select([p.stdout],[],[],1.5)[0]
        hello=struct.unpack('=4I',p.stdout.read(16))
        assert hello==(ABI,4194304,4096,4000000)
        proc=Path('/proc')/str(p.pid)
        limits=dict(item.split(':',1) for item in (proc/'status').read_text().splitlines())
        assert int(limits['NoNewPrivs'])==1 and int(limits['Seccomp'])==2
        assert {f.name for f in (proc/'fd').iterdir()}=={'0','1','2'}
        reply,_=p.communicate(struct.pack('=4I',ABI,kind,len(raw),allowance)+raw,timeout=3)
        if not allowed:
            assert p.returncode==4 and not reply
            return
        assert p.returncode==0,p.returncode
        abi,codec,w,h,size=struct.unpack('=5I',reply[:20])
        assert abi==ABI and codec==kind and len(reply)==size+20 and size==w*h*4
        with Image.open(path) as reference:
            assert reference.size==(w,h)
            assert reference.convert('RGBA').tobytes()==reply[20:],path.name

def page(images,count,exe=HOST,screen=False,style='display:block'):
    html=root/'index.html'
    html.write_text('<title>Raster</title><body style="margin:0;background:white">'+
                    ''.join(f'<img style="{style}" src="{name}">' for name in images))
    args=[exe,'--cpu','--dump']
    if screen:args+=['--screenshot',root/'page.png','--width','600','--height','420']
    result=subprocess.run([*args,html],cwd=root,text=True,capture_output=True,timeout=7,check=True)
    assert f'images={count} ' in result.stdout,result.stdout
    if screen:
        with Image.open(root/'page.png') as im:
            rgb=im.convert('RGB')
            colors=list(rgb.get_flattened_data() if hasattr(rgb,'get_flattened_data') else rgb.getdata())
            assert colors.count((255,0,0))>=800
            assert sum(r<5 and g<5 and b>250 for r,g,b in colors)>=800
            if style.startswith('display:inline'):
                assert rgb.getpixel((24,12))==(255,0,0) and rgb.getpixel((72,12))[2]>250
            else:assert rgb.getpixel((24,36))[2]>250

with tempfile.TemporaryDirectory(dir='tmp') as temp:
    root=Path(temp).resolve()
    png=root/'alpha.png'
    im=Image.new('RGBA',(48,24),'red')
    im.putpixel((1,1),(0,255,0,128))
    im.putpixel((1,2),(0,0,0,0))
    im.save(png)
    isolated(png,1)
    isolated(png,1,48*24)
    isolated(png,1,48*24-1,False)
    for name,options,mode,color in [
        ('rgb',{},'RGB','blue'),('gray',{'progressive':True},'L',128),
        ('print',{},'CMYK',(10,50,125,80))]:
        path=root/(name+'.jpg')
        Image.new(mode,(48,24),color).save(path,quality=95,**options)
        isolated(path,2)
    print('Raster IPC: ready before bytes, 4 RGBA oracle matches, exact pixel budget')
    Image.new('RGB',(4097,1),'red').save(root/'wide.png')
    isolated(root/'wide.png',1,allowed=False)
    page(['alpha.png','wide.png','rgb.jpg'],2,screen=True)
    page(['alpha.png','rgb.jpg'],2,screen=True,style='display:inline;width:48px;height:24px')
    # One 4 MP image plus a 1 MP image exactly fills the per-document ceiling;
    # a rejected over-budget image never consumes its smaller sibling's slot.
    for n,shape in [('large',(2000,2000)),('over',(1001,1000)),('exact',(1000,1000))]:
        Image.new('RGB',shape,'red').save(root/(n+'.png'))
    page(['large.png','over.png','exact.png','rgb.jpg'],2)
    host=root/'detached'
    shutil.copy2(HOST,host)
    page(['alpha.png','rgb.jpg'],0,host)
    print('Raster GUI path: red PNG and blue JPEG, side and document ceilings, no fallback')
