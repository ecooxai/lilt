#!/usr/bin/python3
"""Drive the normal binary on a private X server. No network, camera or speakers.

Use --write-demo for local reproduction. The generated files have all input
embedded in a classic script. Playback receives only the explicitly appended
prefix of each clip; it cannot read ahead into the staged JS arrays.
"""
import argparse, json, os, re, subprocess, tempfile, time
from pathlib import Path
from trial_prefix import site


def make_page(folder,fmt,paired=False,seek=False):
    sources=site(folder,fmt,paired,seek)
    chunks=[list(sources['/piece/'+str(i)][1]) for i in range(4)]
    program='const localParts='+json.dumps(chunks,separators=(',',':'))+';\n'
    js=sources['/app.js'][1].decode()
    hook="await fetch('/piece/'+loaded)"
    assert js.count(hook)==1
    js=js.replace(hook,"new Response(new Uint8Array(localParts[loaded]))")
    if paired:
        audio=[list(sources['/audio/'+str(i)][1]) for i in range(4)]
        program+='const localAudio='+json.dumps(audio,separators=(',',':'))+';\n'
        hook="await fetch('/audio/'+loaded)"
        assert js.count(hook)==1
        js=js.replace(hook,"new Response(new Uint8Array(localAudio[loaded]))")
    program+=js
    assert len(program.encode())<131072 and 'fetch(' not in program
    page=sources['/'+fmt][1].decode().replace('Private HTTPS fixture.','Local file fixture.')
    page,c=re.subn(r'<script src="/app.js" integrity="[^"]+"></script>',
                    lambda m:'<script>'+program+'</script>',page)
    assert c==1
    path=folder/('local-'+fmt+'.html')
    path.write_text(page)
    return path


def drive(folder,page,seek=False):
    from PIL import Image
    fmt=page.stem[6:]
    def x(*args):
        return subprocess.check_output(['xdotool',*args],stderr=subprocess.DEVNULL,
                                       timeout=3,text=True).strip()
    def title():
        if proc.poll() is not None:raise RuntimeError('browser terminated')
        return x('getwindowname',win).split('  ·')[0]
    def awaiting(label,ms=0):
        limit=time.monotonic()+4
        while time.monotonic()<limit:
            now=title()
            if now.startswith(label) and int(now.rsplit(':',1)[1])>=ms:
                print(fmt,now,flush=True)
                return int(now.rsplit(':',1)[1])
            time.sleep(.03)
        raise AssertionError((fmt,'expected',label,ms,'saw',title()))
    def click():
        assert x('getwindowpid',win)==str(proc.pid)
        x('mousemove','--window',win,'135','567','click','1')
    def toggle():
        assert x('getwindowpid',win)==str(proc.pid)
        x('mousemove','--window',win,'290','300','click','1')
    def frame(phase):
        assert x('getwindowpid',win)==str(proc.pid)
        path=folder/(fmt+'-'+phase+'.png')
        subprocess.run(['import','-silent','-window',win,str(path)],check=True,timeout=4)
        with Image.open(path) as screen:
            r,g,b=screen.convert('RGB').getpixel((290,300))
            red=r>=220 and max(g,b)<45
            blue=b>=220 and max(g,r)<45
            assert red if phase!='blue' else blue,(phase,r,g,b)
            # Text on the native light button must be legible on a dark page.
            region=screen.convert('RGB').crop((70,558,275,578))
            ink=sum(max(region.getpixel((x,y)))<100 for y in range(region.height) for x in range(region.width))
            assert ink>45,('missing button ink',ink)
        if seek and fmt=='mp4' and os.environ.get('LILT_TEST_VISUALS')=='1':
            target=Path('tmp')/('replay-'+phase+'.png')
            target.write_bytes(path.read_bytes())
        print(fmt,phase,(r,g,b),'button ink',ink,flush=True)
    env=dict(os.environ,XDG_CONFIG_HOME=str(folder/'profile'),NO_AT_BRIDGE='1',SDL_AUDIODRIVER='dummy')
    proc=subprocess.Popen(['./build/lilt','--cpu','--enable-local-scripts',str(page.resolve())],
                          env=env,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL)
    try:
        deadline=time.monotonic()+8
        while time.monotonic()<deadline:
            try:
                win=x('search','--onlyvisible','--pid',str(proc.pid)).splitlines()[0]
                if x('getwindowpid',win)==str(proc.pid):break
            except (subprocess.CalledProcessError,IndexError):pass
            time.sleep(.05)
        else:raise RuntimeError('no owned window')
        x('windowfocus','--sync',win)
        awaiting('Ready:1:0:')
        time.sleep(.15);click()
        at=awaiting('Playing:1:1:',110)
        frame('red')
        time.sleep(.49)
        held=awaiting('Playing:1:1:',at)
        time.sleep(.16)
        assert awaiting('Playing:1:1:',at)==held and at<=held<625
        if seek:
            click()
            awaiting('Seeking:1:1:')
            time.sleep(.18)
            awaiting('Seeking:1:1:')
            frame('pending')
        click()
        assert awaiting('Playing:3:1:',1250 if seek else 1180)>held
        frame('blue')
        if seek:
            toggle()
            awaiting('Paused:3:1:')
            click()
            assert awaiting('Rewound:3:1:')==250
            frame('rewound')
            time.sleep(.2)
            assert awaiting('Rewound:3:1:')==250
            toggle()
            awaiting('Playing:3:1:',320)
        click()
        assert 1900<=awaiting('Ended:4:1:')<=2250
        if seek:
            toggle()
            assert 0<awaiting('Playing:4:1:',60)<900
            frame('replay')
        x('key','ctrl+w')
        assert proc.wait(timeout=4)==0
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:proc.wait(timeout=3)
            except subprocess.TimeoutExpired:proc.kill();proc.wait()


def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--split',action='store_true',help='separate muted PCM and video sources')
    ap.add_argument('--seek',action='store_true',help='verify seek, paused rewind and post-EOF replay')
    ap.add_argument('--write-demo',action='store_true',help='emit demo files without starting X or the app')
    args=ap.parse_args()
    if not args.write_demo:
        if not os.environ.get('LILT_ISOLATED_SMOKE') or not re.fullmatch(r':[1-9]\d{2,}',os.environ.get('DISPLAY','')) or os.environ['DISPLAY']==':100':
            raise SystemExit('Use LILT_ISOLATED_SMOKE=1 xvfb-run -a -n 110 -s "-screen 0 1280x900x24"')
    os.umask(0o077)
    tag='dual-' if args.split else 'mse-'
    tmp=tempfile.TemporaryDirectory(prefix=tag+'local-progress-',dir='tmp') if not args.write_demo else None
    folder=Path(tmp.name if tmp else tempfile.mkdtemp(prefix=tag+'demo-',dir='tmp'))
    try:
        subprocess.run(['sh','media/dual/fixtures.sh' if args.split else 'media/mse/fixtures.sh',str(folder)],check=True,timeout=18)
        for fmt in ('mp4','webm'):
            page=make_page(folder,fmt,args.split,args.seek)
            if args.write_demo:print('./build/lilt --enable-local-scripts',page)
            else:drive(folder,page,args.seek)
    finally:
        if tmp:tmp.cleanup()

if __name__=='__main__':main()
