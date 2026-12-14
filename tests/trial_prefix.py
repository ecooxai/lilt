#!/usr/bin/python3
"""Verify real visible playback before the last network response on both containers."""
from pathlib import Path
from contextlib import ExitStack
from threading import Thread
from http.server import ThreadingHTTPServer
import argparse,os,subprocess,tempfile,time
from trial_gtk import Sender,test_context,sri

def pieces(data,fmt):
    # Test sources are our deterministic FFmpeg container fixtures only.
    unit=b'moof' if fmt=='mp4' else b'\x1f\x43\xb6\x75'
    at=0;found=[]
    while True:
        at=data.find(unit,at)
        if at<0:break
        found.append(at);at+=4
    assert len(found)>=4,found
    ends=[0]+[j+16 for j in found[1:4]]+[len(data)]
    out=[data[i:j] for i,j in zip(ends,ends[1:])]
    assert all(16<len(x)<=16384 for x in out)
    return out

def site(folder,fmt,paired=False,seek=False,vorbis=False):
    path=folder/(('video.' if paired else 'segments.')+fmt)
    data=path.read_bytes()
    parts=pieces(data,fmt)
    mime='video/mp4; codecs="avc1.42E01E,mp4a.40.2"' if fmt=='mp4' else 'video/webm; codecs="vp9,opus"'
    audio=[]
    if paired:
        voice=folder/('vorbis.webm' if vorbis else 'audio.'+fmt)
        audio=pieces(voice.read_bytes(),fmt)
        mime='video/mp4; codecs=avc1.42c00a' if fmt=='mp4' else 'video/webm; codecs=vp9'
        sound='audio/mp4; codecs=mp4a.40.2' if fmt=='mp4' else 'audio/webm; codecs=opus'
        if vorbis:sound='audio/webm; codecs=vorbis'
    script="""
    const display=document.getElementById('screen'),button=document.getElementById('play');
    const source=new MediaSource();
    let sb,loaded=0,canPlay=false,goal=1,settled=0;
    function show(label) {
      const time=Math.round(display.currentTime*1000);
      document.title=[label,loaded,settled,time].join(':');
      document.getElementById('status').textContent=label+'   /   '+loaded+' of 4 pieces   /   '+time+' ms';
    }
    async function read(){
      try{
        const reply=await fetch('/piece/'+loaded);
        if(!reply.ok)throw Error('failed');
        const input=reply.body.getReader(),chunks=[];
        for(;;){const x=await input.read();if(x.done)break;chunks.push(x.value)}
        const bytes=await new Blob(chunks).arrayBuffer();
        sb.appendBuffer(bytes);
      }catch(e){document.title='read-error:'+e.name}
    }
    source.onsourceopen=()=>{
      sb=source.addSourceBuffer('TYPE');
      sb.onupdateend=()=>{
        loaded++;
        if(loaded<goal){read();return}
        if(loaded===4){source.endOfStream();button.textContent='All pieces received'}
        if(loaded===1){canPlay=true;button.textContent='Play the first piece'}
        if(loaded===3)button.textContent='Retrieve the final piece';
        show(loaded===1?'Ready':'Streaming');
      };
      read();
    };
    display.onplaying=()=>show('Playing');
    display.ontimeupdate=()=>{if(!display.ended)show(display.paused?'Paused':'Playing')};
    display.onpause=()=>show('Paused');
    display.onended=()=>show('Ended');
    display.onerror=()=>show('Error');
    display.src=URL.createObjectURL(source);
    button.onclick=()=>{
      if(canPlay){
        canPlay=false;button.textContent='Request two more pieces';
        display.play().then(()=>{settled++;show('Playing')},()=>show('Denied'));return;
      }
      if(loaded===1||loaded===3){goal=loaded===1?3:4;read()}
    };
    """.replace('TYPE',mime)
    if paired:
        script=script.replace('sb.onupdateend=()=>{',"""
        const sound=source.addSourceBuffer('AUDIO');
        sb.onupdateend=async()=>{
          try{
            const reply=await fetch('/audio/'+loaded);
            if(!reply.ok)throw Error('failed');
            sound.appendBuffer(await reply.arrayBuffer())
          }catch(e){document.title='audio-error:'+e.name}
        };
        sound.onupdateend=()=>{""".replace('AUDIO',sound))
    if seek:
        # The buffered range starts at coded media time, not necessarily
        # rendered clock zero. Muxed WebM commonly starts at +7 ms.
        first_pts=float(subprocess.check_output(
            ['ffprobe','-v','error','-select_streams','v:0','-read_intervals','%+#1',
             '-show_entries','packet=pts_time','-of','csv=p=0',str(path)],
            timeout=4,text=True).strip().split(',')[0])
        if vorbis:
            # Keep the oracle independent of the script parser: a Vorbis
            # priming block outputs no samples. Use the first decoded PCM PTS.
            import json
            probe=json.loads(subprocess.check_output(
                ['ffprobe','-v','error','-select_streams','a:0','-read_intervals','%+#4',
                 '-show_entries','frame=best_effort_timestamp_time,nb_samples','-of','json',str(voice)],
                timeout=4,text=True))
            timed=[x for x in probe['frames'] if x['nb_samples']>0]
            first_pts=max(first_pts,float(timed[0]['best_effort_timestamp_time']))
            assert 0<first_pts<.05
            print('First independent audio/video overlap:',first_pts,flush=True)
        assert 0<=first_pts<=0.05
        script=script.replace("button.onclick=()=>{","""
        let jumps=0,landings=0,earlier;
        display.onseeking=()=>show('Seeking');
        display.onseeked=()=>{
          landings++;
          if(display.seeking||display.seekable.length!==1||display.seekable.start(0)!==0||
             display.seekable.end(0)<1.25||earlier.end(0)>0.7)throw Error('seek bounds');
          if(landings===1){
            const seen=display.played;
            if(seen.length!==1||seen.end(0)>.7||seen.end(0)<=seen.start(0))throw Error('seek counted as played');
          }
          if(landings===2){
            if(!display.paused||Math.abs(display.currentTime-.25)>.001)throw Error('seek pause');
            show('Rewound')
          }
        };
        button.onclick=()=>{
          if(!canPlay&&loaded===1&&jumps===0){
            earlier=display.buffered;
            if(earlier.length!==1||Math.abs(earlier.start(0)-FIRST_PTS)>.000002||earlier.end(0)<.4||earlier.end(0)>.7)
              throw Error('prefix');
            let denied=false;
            try{earlier.end(1)}catch(e){denied=e.name==='IndexSizeError'}
            if(!denied)throw Error('invalid index');
            display.currentTime=1.25;jumps++;return
          }
          if(loaded===3&&jumps===1){
            if(landings!==1||!display.paused)throw Error('missing first seek');
            display.currentTime=.25;jumps++;return
          }
        """).replace('FIRST_PTS',str(first_pts))
    script=script.encode()
    page="""<!doctype html><meta charset=utf-8><title>Opening</title>
    <style>body{background:#101a29;color:#e6f0ff;margin:40px;font-family:Sans}
    h1{font-size:29px;margin:14px 0 8px} p{font-size:16px;margin:10px 0}
    .label{color:#62dec5;font-size:14px}video{display:block;width:560px;height:315px;}
    #status{color:#9cd7ed}</style><body>
    <p class=label>LILT  /  MEDIA LAB  /  FORMAT</p>
    <h1>Playback before the last byte</h1>
    <p>Private HTTPS fixture. The first piece is red. The third turns blue.</p>
    <video id=screen width=560 height=315 controls></video>
    <p id=status>Preparing the stream…</p><button id=play type=button>Loading…</button>
    <script src="/app.js" integrity="HASH"></script>
    """.replace("FORMAT",fmt.upper()).replace("HASH",sri('sha256',script)).encode()
    print('Synthetic',fmt,'part sizes',list(map(len,parts)),flush=True)
    files={'/'+fmt:('text/html',page),'/app.js':('text/javascript',script)}
    for i,b in enumerate(parts):
        files['/piece/'+str(i)]=('video/'+fmt,b)
        if paired:files['/audio/'+str(i)]=('audio/'+fmt,audio[i])
    return files

def main():
    opts=argparse.ArgumentParser()
    opts.add_argument('--split',action='store_true')
    opts.add_argument('--seek',action='store_true')
    opts.add_argument('--vorbis',action='store_true',help='replace split Opus with a synthetic Vorbis track')
    args=opts.parse_args();paired=args.split or args.vorbis
    start=time.monotonic()
    with ExitStack() as stack:
        tag='dual-codec-prefix-' if args.vorbis else 'dual-prefix-' if paired else 'mse-prefix-'
        source='codec_probe' if args.vorbis else 'dual' if paired else 'mse'
        folder=Path(stack.enter_context(tempfile.TemporaryDirectory(prefix=tag,dir='tmp')))
        subprocess.run(['sh','media/'+source+'/fixtures.sh',str(folder)],check=True,timeout=18)
        tls=test_context(folder.resolve());ports=[];servers=[]
        for fmt in ('mp4','webm'):
            server=stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Sender))
            server.files=site(folder,fmt,paired,args.seek,args.vorbis and fmt=='webm');server.paths=[]
            server.socket=tls.wrap_socket(server.socket,server_side=True)
            Thread(target=server.serve_forever,args=(.05,),daemon=True).start()
            stack.callback(server.shutdown)
            servers.append(server);ports.append(str(server.server_port))
        env={**os.environ,'no_proxy':'127.0.0.1','NO_PROXY':'127.0.0.1',
             'NO_AT_BRIDGE':'1','SDL_AUDIODRIVER':'dummy','XDG_CONFIG_HOME':str(folder.resolve()),'LILT_PAIR_CHECK':str(int(paired)),
             'LILT_SEEK_CHECK':str(int(args.seek)),'LILT_VORBIS_CHECK':str(int(args.vorbis))}
        p=subprocess.run(['./build/trial-gtk',*ports,str((folder/'root.pem').resolve()),'progressive'],
                         timeout=23,env=env,stdout=subprocess.PIPE,text=True)
        print(p.stdout,flush=True)
        for server in servers:print('Requested',server.paths,flush=True)
        p.check_returncode()
        for server in servers:assert server.paths==list(server.files)
        assert p.stdout.count('Prefix visible before final:')==4
        assert p.stdout.count('Prefix clock held:')==2
        assert p.stdout.count('Prefix ended:')==2
    if args.seek:
        for marker in ['Pending jump held','Paused red after rewind','Visible replay after EOF']:
            assert p.stdout.count(marker)==2
    if paired:
        assert p.stdout.count('Timed PCM before EOF:')==4
        assert p.stdout.count('Timed PCM ended:')==2
    if args.vorbis:assert p.stdout.count('Timed PCM ended: 48480 samples')==1
    label='Vorbis GTK: 20 requests, 16 pieces' if args.vorbis else 'split GTK: 20 requests, 16 pieces' if paired else 'progressive GTK: 12 requests, 8 pieces'
    print(f'Private {label}, 4 pre-EOF frames, 2 holds, 2 endings, {time.monotonic()-start:.3f}s')

if __name__=='__main__':main()
