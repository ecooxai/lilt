#!/usr/bin/python3
"""Synthetic data only. Produce one web document per multiplexed test stream."""
from pathlib import Path
import sys,subprocess,tempfile,time
ROOT=Path(__file__).resolve().parent.parent
def make_page(dir, name, action=False):
    path=dir/('segments.'+name)
    b=path.read_bytes()
    assert len(b)<26500
    arr=','.join(str(x) for x in b)
    mime='  Video/MP4 ; Codecs="avc1.42E01E,mp4a.40.2"  ' if name=='mp4' else 'video/webm; codecs="vp9,opus"'
    s="""<!doctype html><html lang=en><meta charset=utf-8><title>Segment lab</title>
    <style>body{margin:24px;background:#f5f7fb;color:#15334b;font-family:Sans}h1{font-size:28px;margin:0 0 10px;}p{margin:6px 0}video{display:block;width:448px;height:252px;}</style>
    <body><h1>Segment lab</h1><p id=status>Loading local test bytes</p>
    <video id=screen width=448 height=252 controls></video>
    <p>Two seconds of synthetic video. Click to play. Red, then blue.</p><button id=start type=button>Prepare clip</button>
    <script>
    function prepare(){
      const type='MIME';
      const src=new MediaSource(),element=document.getElementById('screen');
      if(!MediaSource.isTypeSupported(type)||MediaSource.isTypeSupported('image/png'))throw Error('type');
      if(element.canPlayType(type)!=='probably'||src.readyState!=='closed')throw Error('initial');
      let pieces=0,notifications=0,entered=0,abortCount=0;
      const bytes=new Uint8Array([ARRAY]);
      const url=URL.createObjectURL(src);
      element.src=url;
      src.addEventListener('sourceended',()=>{
        if(src.readyState==='ended'&&pieces===5&&notifications===5&&abortCount===1&&entered===5&&src.sourceBuffers.length===1){
           document.getElementById('status').textContent='5 chunks · '+bytes.length+' bytes · ready';
           document.title='ready:FORMAT:'+bytes.length;
        }
      });
      src.onsourceopen=()=>{
        if(src.readyState!=='open'||element.currentSrc!==url)throw Error('open');
        URL.revokeObjectURL(url);
        const sink=src.addSourceBuffer(type);
        if(!(sink instanceof SourceBuffer)||sink.updating||sink!==src.activeSourceBuffers[0])throw Error('buffer');
        const stops=[1,31,201,Math.floor(bytes.length/2),bytes.length];
        let offset=0;
        sink.addEventListener('updatestart',()=>{if(sink.updating)entered++;});
        sink.onabort=()=>abortCount++;
        sink.onupdate=()=>{if(!sink.updating)notifications++;};
        sink.onupdateend=()=>{
          if(sink.updating)throw Error('race');
          if(pieces===stops.length){src.endOfStream();return;}
          const end=stops[pieces++],view=bytes.subarray(offset,end);
          sink.appendBuffer(pieces===1?view.slice().buffer:view);
          if(!sink.updating)throw Error('awaiting');
          view.fill(0);
          offset=end;
        };
        sink.appendBuffer(new Uint8Array([1,2,3]));
        sink.abort();
      }
    }
    ACTION
    </script></body></html>"""
    s=s.replace('MIME',mime).replace('ARRAY',arr).replace('FORMAT',name)
    s=s.replace('ACTION','start.onclick=prepare;' if action else 'prepare();')
    out=dir/(name+('-button' if action else '')+'.html')
    out.write_text(s)
    return out,len(b)

def run(d):
    subprocess.run(['sh','media/mse/fixtures.sh',str(d.relative_to(ROOT))],check=True,timeout=15)
    for fmt in ('mp4','webm'):
        page,size=make_page(d,fmt)
        make_page(d,fmt,True)
        cmd=['./build/lilt','--dump','--enable-local-scripts','--screenshot',str(d/(fmt+'.png')),str(page)]
        p=subprocess.run(cmd,text=True,timeout=8,capture_output=True)
        print(fmt,p.returncode,p.stdout[:130],p.stderr[:80],flush=True)
        assert p.returncode==0 and f'title="ready:{fmt}:{size}"' in p.stdout and 'scripts=1' in p.stdout
    if '--gui' in sys.argv:
        subprocess.run(['./build/mse-gui',str(d/'mp4.html'),str(d/'webm-button.html')],check=True,timeout=24)
if __name__=='__main__':
    with tempfile.TemporaryDirectory(prefix='mse-ui-',dir=ROOT/'tmp') as folder:
        run(Path(folder))
