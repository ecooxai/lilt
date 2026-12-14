#!/usr/bin/python3
"""Synthetic, independently encoded and multiplexed streams. No external data."""
from pathlib import Path
import sys,subprocess,tempfile,time
ROOT=Path(__file__).resolve().parent.parent
def make_page(dir, name, action=False, dual=False, network=False):
    path=dir/(('video.' if dual else 'segments.')+name)
    video=path.read_bytes()
    audio=(dir/('audio.'+name)).read_bytes() if dual else b''
    # Choose a real fragment boundary for these generated inputs only.
    # Half the bytes may still be metadata or an incomplete first fragment.
    def first_unit(data):
        if not data:return 0
        marker=b'moof' if name=='mp4' else b'\x1f\x43\xb6\x75'
        cut=data.index(marker,data.index(marker)+4)+16
        assert 201<cut<len(data)
        return cut
    b=video+audio
    assert len(b)<26500
    arr='' if network else ','.join(str(x) for x in b)
    mime='  Video/MP4 ; Codecs="avc1.42E01E,mp4a.40.2"  ' if name=='mp4' else 'video/webm; codecs="vp9,opus"'
    audio_type='audio/mp4; codecs="mp4a.40.2"' if name=='mp4' else 'audio/webm; codecs="opus"'
    if dual and network:
        # ISO and WebM video containers can declare sole audio tracks.
        # Existing local coverage continues to use audio/mp4 and audio/webm.
        audio_type=audio_type.replace('audio/', 'video/')+'; variant="demux;2"'
    if dual:
        mime='video/mp4; codecs="avc1.42E01E"' if name=='mp4' else 'video/webm; codecs="vp9"'
    s="""<!doctype html><html lang=en><meta charset=utf-8><title>Segment lab</title>
    <style>body{margin:24px;background:#f5f7fb;color:#15334b;font-family:Sans}h1{font-size:28px;margin:0 0 10px;}p{margin:6px 0}video{display:block;width:448px;height:252px;}</style>
    <body><h1>Segment lab</h1><p id=status>Loading local test bytes</p>
    <video id=screen width=448 height=252 controls></video>
    <p>Two seconds of synthetic video. Click to play. Red, then blue.</p><button id=start type=button>Prepare clip</button>
    <script>
    function prepare(){
      const type='MIME',audioType='SOUND',dual=DUAL,tracks=dual?2:1;
      const src=new MediaSource(),element=document.getElementById('screen');
      if(!MediaSource.isTypeSupported(type)||MediaSource.isTypeSupported('image/png'))throw Error('type');
      if(MediaSource.isTypeSupported('video/webm')||element.canPlayType('video/webm')!=='maybe')throw Error('codec required');
      if(element.canPlayType(type)!=='probably'||src.readyState!=='closed')throw Error('initial');
      if(!element.paused || !Number.isNaN(element.duration) || element.currentTime || element.ended ||
         element.readyState || element.seeking || element.videoWidth || element.videoHeight)throw Error('preload');
      let pieces=0,notifications=0,entered=0,abortCount=0;
      let loaded=0,starts=0,playing=0,stops=0,progress=0,seeks=0,seekDone=0,sound=0;
      let denied=0,settled=0;
      const initialPlayed=element.played;
      if(initialPlayed.length||!Number.isNaN(src.duration))throw Error('initial media state');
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
        checkEvent(e);
        const played=element.played;
        if(initialPlayed.length||played.length!==1||played.start(0)>.25||played.end(0)<1.6||
           played.end(0)>2.2)throw Error('played snapshot');
        if(element.ended&&element.paused&&progress>=4)show('ended');
      };
      const bytes=new Uint8Array([ARRAY]);
      const url=URL.createObjectURL(src);
      element.src=url;
      element.play().catch(e=>{if(e.name==='NotAllowedError')denied++;});
      let firstEmpty,firstPiece,pieceEnd,preEnd;
      function ranges(){
        const values=Array.from(src.sourceBuffers,x=>x.buffered);
        const playable=element.buffered;
        if(!(playable instanceof TimeRanges)||values.some(t=>!(t instanceof TimeRanges)))throw Error('brand');
        if(values.some(t=>!t.length)){
          if(playable.length)throw Error('one track still empty');
          return playable;
        }
        const lo=Math.max(...values.map(t=>t.start(0))),hi=Math.min(...values.map(t=>t.end(0)));
        if(values.some(t=>t.length!==1)||playable.length!==1||
           playable.start(0)!==lo||playable.end(0)!==hi)throw Error('track intersection');
        return playable;
      }
      src.addEventListener('sourceended',()=>{
        const last=ranges();
        if(!Number.isFinite(src.duration)||Math.abs(src.duration-2)>.055)throw Error('duration');
        if(!firstEmpty||firstEmpty.length!==0||!firstPiece||firstPiece.end(0)!==pieceEnd||
           pieceEnd<=0||pieceEnd>=1.95||last.length!==1||preEnd!==last.end(0)||
           last.start(0)<0||last.start(0)>.050||Math.abs(last.end(0)-2)>.055)
          throw Error('snapshot or frame timestamps');
        if(denied===1&&src.readyState==='ended'&&pieces===5*tracks&&notifications===5*tracks&&abortCount===tracks&&entered===5*tracks&&src.sourceBuffers.length===tracks){
           document.getElementById('status').textContent=tracks+' buffer(s) · '+pieces+' chunks · '+bytes.length+' bytes · ready';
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
        function deliver(sink,chunk){
          if(!(sink instanceof SourceBuffer)||sink.updating)throw Error('buffer');
          firstEmpty=sink.buffered;
          if(firstEmpty.length||firstEmpty===sink.buffered)throw Error('initial ranges');
          const first=sink===video?VIDEO_UNIT:AUDIO_UNIT;
          const stops=[1,31,201,first,chunk.length];
          let offset=0,index=0;
          sink.addEventListener('updatestart',()=>{if(sink.updating)entered++;});
          sink.onabort=()=>abortCount++;
          sink.onupdate=()=>{if(!sink.updating)notifications++;};
          sink.onupdateend=()=>{
            if(sink.updating)throw Error('race');
            const now=ranges();
            if(now.length&&now.end(0)<1.95&&!firstPiece){firstPiece=now;pieceEnd=now.end(0);}
            if(index===stops.length){
              if(++done===tracks){preEnd=ranges().end(0);src.endOfStream();}
              return;
            }
            const end=stops[index++],view=chunk.subarray(offset,end);
            sink.appendBuffer(index===1?view.slice().buffer:index===3?new DataView(view.buffer,view.byteOffset,view.byteLength):view);
            if(!sink.updating)throw Error('awaiting');
            view.fill(0);
            offset=end;pieces++;
          };
          sink.appendBuffer(new Uint8Array([1,2,3]));
          sink.abort();
        }
        let done=0,video,audio;
        if(dual){
          if(!MediaSource.isTypeSupported(audioType)||MediaSource.isTypeSupported('audio/webm; codecs="avc1"'))throw Error('audio');
          const first='FORMAT'==='webm';
          if(first)audio=src.addSourceBuffer(audioType);
          video=src.addSourceBuffer(type);
          if(!first){
            let mismatch=false;
            try{src.addSourceBuffer('audio/webm; codecs="opus"');}catch(e){mismatch=e.name==='NotSupportedError';}
            if(!mismatch)throw Error('mixed family');
            audio=src.addSourceBuffer(audioType);
          }
          if(src.sourceBuffers.length!==2||src.sourceBuffers[+first]!==video||src.activeSourceBuffers[+(!first)]!==audio)throw Error('order');
          let duplicate=false;
          try{src.addSourceBuffer(audioType);}catch(e){duplicate=e.name==='QuotaExceededError';}
          if(!duplicate)throw Error('duplicate');
          deliver(audio,bytes.subarray(SPLIT));
        }else{
          video=src.addSourceBuffer(type);
          if(video!==src.activeSourceBuffers[0])throw Error('one buffer');
        }
        deliver(video,bytes.subarray(0,SPLIT));
      }
    }
    ACTION
    </script></body></html>"""
    if network:
        assert dual
        # Same media and event assertions as the file test, but data arrives
        # via eight bounded GETs, not an array literal in generated HTML.
        s=s.replace('const bytes=new Uint8Array([ARRAY]);','')
        s=s.replace('5*tracks','4*tracks')
        s=s.replace('[1,31,201,first,chunk.length]','[1,31,first,chunk.length]')
        s=s.replace('Loading local test bytes','Loading isolated HTTPS test media')
        s=s.replace('    ACTION','''    const bytes=new Uint8Array(TOTAL_SIZE);
    const download=async(kind,start,size)=>{
      for(let i=0;i<4;i++){
        const r=await fetch('/'+kind+'/'+i);
        if(!r.ok||r.headers.get('Content-Type')!==kind+'/FORMAT')throw Error('type');
        const block=new Uint8Array(await r.arrayBuffer());
        const at=Math.floor(i*size/4),after=Math.floor((i+1)*size/4);
        if(!r.bodyUsed||block.byteLength!==after-at)throw Error('short read');
        bytes.set(block,start+at);
      }
    };
    const begin=()=>Promise.all([download('video',0,SPLIT),download('audio',SPLIT,TOTAL_SIZE-SPLIT)])
      .then(prepare).catch(e=>document.title='failed:'+e.name);
    ACTION
'''.replace('TOTAL_SIZE',str(len(b))))
    s=s.replace('VIDEO_UNIT',str(first_unit(video))).replace('AUDIO_UNIT',str(first_unit(audio)))
    s=s.replace('SOUND',audio_type).replace('DUAL','true' if dual else 'false').replace('SPLIT',str(len(video)))
    s=s.replace('MIME',mime).replace('ARRAY',arr).replace('FORMAT',name)
    init='begin' if network else 'prepare'
    s=s.replace('ACTION',f'start.onclick={init};' if action else f'{init}();')
    out=dir/(name+('-button' if action else '')+'.html')
    out.write_text(s)
    return out,len(b)

def run(d,dual=False):
    stage='dual' if dual else 'mse'
    print("Segment delivery:",stage,flush=True)
    subprocess.run(['sh','media/'+stage+'/fixtures.sh',str(d.relative_to(ROOT))],check=True,timeout=15)
    for fmt in ('mp4','webm'):
        page,size=make_page(d,fmt,dual=dual)
        make_page(d,fmt,True,dual)
        cmd=['./build/lilt','--dump','--enable-local-scripts','--screenshot',str(d/(fmt+'.png')),str(page)]
        p=subprocess.run(cmd,text=True,timeout=8,capture_output=True)
        print(fmt,p.returncode,p.stdout[:130],p.stderr[:80],flush=True)
        assert p.returncode==0 and f'title="ready:{fmt}:{size}"' in p.stdout and 'scripts=1' in p.stdout
        assert 'errors=0 ' in p.stdout
        print('TimeRanges before and after EOF, immutable snapshot, track intersection:',stage,fmt,'OK')
        # The CLI compacts detached elements independently of the live GUI.
        # Select the newly generated video, not a same-tag detached decoy.
        custom=d/('created-'+fmt+'.html')
        html=page.read_text().replace('<video id=screen width=448 height=252 controls></video>', '<div id=slot></div>')
        assert '<video' not in html
        html=html.replace('<script>',"""<script>
        document.createElement('video');
        const clip=document.createElement('video');
        clip.controls=true;clip.width=448;clip.height=252;clip.id='screen';
        document.getElementById('slot').appendChild(clip);
        """)
        custom.write_text(html)
        other=subprocess.run([*cmd[:-1],str(custom)],text=True,timeout=8,capture_output=True,check=True)
        assert f'title="ready:{fmt}:{size}"' in other.stdout and 'scripts=1' in other.stdout,other.stdout[:200]
        assert 'errors=0 ' in other.stdout
        print('Dynamic local MediaSource and detached-node compaction:',stage,fmt,'OK')
    if '--gui' in sys.argv:
        subprocess.run(['./build/mse-gui',str(d/'mp4.html'),str(d/'webm-button.html'),stage],check=True,timeout=24)
if __name__=='__main__':
    if '--dual-only' not in sys.argv:
        with tempfile.TemporaryDirectory(prefix='mse-ui-',dir=ROOT/'tmp') as folder:
            run(Path(folder))
    with tempfile.TemporaryDirectory(prefix='dual-ui-',dir=ROOT/'tmp') as folder:
        run(Path(folder),True)
