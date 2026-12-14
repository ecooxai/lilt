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
      if(!element.paused || !Number.isNaN(element.duration) || element.currentTime || element.ended ||
         element.readyState || element.seeking || element.videoWidth || element.videoHeight)throw Error('preload');
      let pieces=0,notifications=0,entered=0,abortCount=0;
      let loaded=0,starts=0,playing=0,stops=0,progress=0,seeks=0,seekDone=0,sound=0;
      let denied=0,settled=0;
      const status=document.getElementById('status');
      function checkEvent(e){
        if(e.target!==element||e.bubbles||e.cancelable)throw Error('event target');
      }
      function show(label){
        if(!loaded||!playing)return;
        const ms=Math.round(1000*element.currentTime);
        document.title=[label,'FORMAT',loaded,starts,playing,stops,seeks,seekDone,sound,settled,ms].join(':');
        status.textContent=label+' · '+element.videoWidth+' × '+element.videoHeight+' · '+ms+' ms · '+progress+' updates';
      }
      element.onloadedmetadata=e=>{
         checkEvent(e);
         if(element.videoWidth!==96||element.videoHeight!==64||element.readyState<1||
            ('FORMAT'==='mp4'&&!(element.duration>1.8&&element.duration<2.3)))throw Error('metadata');
         loaded++;
      };
      element.addEventListener('play',e=>{checkEvent(e);if(!element.paused)starts++;});
      element.onplaying=e=>{
        checkEvent(e);if(!element.paused&&!element.ended&&element.readyState>=3)playing++;
        show('playing');
      };
      element.onpause=e=>{checkEvent(e);if(element.paused)stops++;show('paused');};
      element.onseeking=e=>{checkEvent(e);if(element.seeking)seeks++;};
      element.onseeked=e=>{checkEvent(e);if(!element.seeking)seekDone++;show('playing');};
      element.onvolumechange=e=>{checkEvent(e);if(element.muted===!!(sound%2))sound++;show('playing');};
      element.ontimeupdate=e=>{
        checkEvent(e);if(element.currentTime>=0)progress++;
        show(element.paused?'paused':'playing');
      };
      element.onended=e=>{
        checkEvent(e);if(element.ended&&element.paused&&progress>=4)show('ended');
      };
      const bytes=new Uint8Array([ARRAY]);
      const url=URL.createObjectURL(src);
      element.src=url;
      element.play().catch(e=>{if(e.name==='NotAllowedError')denied++;});
      src.addEventListener('sourceended',()=>{
        if(denied===1&&src.readyState==='ended'&&pieces===5&&notifications===5&&abortCount===1&&entered===5&&src.sourceBuffers.length===1){
           document.getElementById('status').textContent='5 chunks · '+bytes.length+' bytes · ready';
           document.title='ready:FORMAT:'+bytes.length;
           const toggle=document.getElementById('start');
           toggle.textContent='Play / pause';
           toggle.onclick=()=>{
               if(!element.paused){element.pause();return;}
               element.play().then(()=>{
                   if(element.paused||!playing||element.readyState<2)throw Error('premature play');
                   settled++;show('playing');
               });
           };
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
