"""Project-owned viewport integration checks (no live sites or WPT claims)."""
import json,subprocess,tempfile
from pathlib import Path
from PIL import Image
sizes=[(800,600),(600,800),(640,640),(639,928),(1121,480)]
criteria=[
    ('',lambda w,h:True),
    ('all',lambda w,h:True),
    ('screen',lambda w,h:True),
    ('print',lambda w,h:False),
    ('not print',lambda w,h:True),
    ('only screen and (min-width: 40em)',lambda w,h:w>=640),
    ('screen and (max-height: 40rem)',lambda w,h:h<=640),
    ('(orientation: portrait)',lambda w,h:w<=h),
    ('(ORIENTATION: landscape)',lambda w,h:w>h),
    ('(min-aspect-ratio: 4 / 3)',lambda w,h:w*3>=4*h),
    ('(width: 800px)',lambda w,h:w==800),
    ('(width >= 800px)',lambda w,h:w>=800),
    ('(width < 800px)',lambda w,h:w<800),
    ('(600px <= height <= 800px)',lambda w,h:600<=h<=800),
    ('(48rem > width >= 480px)',lambda w,h:768>w>=480),
    ('(max-height: 5in), print',lambda w,h:h<=480),
    ('screen and ((width > 600px) or (orientation: portrait))',lambda w,h:w>600 or w<=h),
    ('not (min-width: 800px)',lambda w,h:w<800),
    ('(min-resolution: 1dppx)',lambda w,h:True),
    ('(resolution: 96dpi)',lambda w,h:True),
    ('(resolution: 2x)',lambda w,h:False),
    ('(width: 12vwxyz)',lambda w,h:False),
    ('(unknown-feature: maybe)',lambda w,h:False),
    ('(width: 800px) junk',lambda w,h:False),
    ('(height > 0)',lambda w,h:True),
    ('(width: 640)',lambda w,h:False),
    ('(prefers-color-scheme: dark)',lambda w,h:False),
    ('(prefers-color-scheme: light)',lambda w,h:True),
    ('(500px > width < 800px)',lambda w,h:False),
    ('(resolution: calc(96dpi - 0x))',lambda w,h:True),
    ('not (max-resolution: 0.75dppx)',lambda w,h:True),
    ('(aspect-ratio: 4 / 3)',lambda w,h:w*3==h*4),
    ('(scripting: enabled)',lambda w,h:True),
    ('(scripting: none)',lambda w,h:False),
    ('(prefers-reduced-motion: no-preference)',lambda w,h:True),
    ('(prefers-reduced-motion)',lambda w,h:False),
    ('(min-width: calc(2 * 12em + 1200px / 4))',lambda w,h:w>=684),
    ('(resolution: calc(2x / 2))',lambda w,h:True),
    ('(resolution: calc(96dpi / 0))',lambda w,h:False),
    ('(width: 6.4e2px)',lambda w,h:w==640),
]
def main():
    with tempfile.TemporaryDirectory(dir="tmp") as wk:
        source=Path(wk)/"viewport.html";png=Path(wk)/"render.png"
        for engine in ('quickjs','v8'):
            for w,h in sizes:
                style='body{margin:0;padding:0}div{display:block;width:10px;height:8px;background:red}'
                nodes=''
                values=[]
                for i,(query,expected) in enumerate(criteria):
                    # Keep each synthetic sheet within the current reflected style-text bound.
                    if i and i%16==0:style+='</style><style>'
                    if query:style+='@media '+query+' {#p%d{background:lime}}'%i
                    else:style+='#p%d{background:lime}'%i
                    nodes+='<div id="p%d"></div>'%i
                    values.append([query,expected(w,h)])
                code=r"""
                let total=0;
                try {
                function ok(x){if(!x){document.title='failed '+total;throw Error('mismatch')}total++}
                ok(innerWidth===W&&innerHeight===H&&devicePixelRatio===1);
                ok(document.documentElement.clientWidth===W&&document.documentElement.clientHeight===H);
                const q=matchMedia('screen');
                ok(q instanceof EventTarget&&q instanceof MediaQueryList&&q!==matchMedia('screen'));
                ok(q.matches&&q.media==='screen'&&q.onchange===null);
                ok(Object.prototype.toString.call(q)==='[object MediaQueryList]');
                let count=0,fn=e=>{ok(e.target===q&&e.matches&&e.media===q.media&&!e.isTrusted);count++};
                q.addListener(fn);q.addEventListener('change',fn);
                const ev=new MediaQueryListEvent('change',{media:'screen',matches:true});
                ok(ev instanceof Event&&ev instanceof MediaQueryListEvent);
                q.dispatchEvent(ev);q.removeListener(fn);q.dispatchEvent(ev);ok(count===1);
                q.onchange=fn;q.dispatchEvent(ev);q.onchange=null;q.dispatchEvent(ev);ok(count===2);
                ok(matchMedia('all,screen').media==='all, screen');
                ok(matchMedia(' ( color   ').media==='(color)');
                ok(matchMedia('color ), ( color').media==='not all, (color)');
                ok(matchMedia('  foo ').media==='foo');
                ok(matchMedia(',').media==='not all, not all');
                ok(matchMedia('(aspect-ratio: 1/3)').media==='(aspect-ratio: 1 / 3)');
                ok(matchMedia('(resolution:calc(2x + 192dpi))').media==='(resolution: calc(4dppx))');
                let rejected=0;
                try{matchMedia()}catch(e){if(e instanceof TypeError)rejected++}
                try{matchMedia('a'.repeat(1025))}catch(e){if(e instanceof RangeError)rejected++}
                ok(rejected===2);
                for(const [text,answer] of tests){
                    if(matchMedia(text).matches!==answer){document.title='bad '+text;throw Error(text)}
                }
                document.title='verified';
                } catch (error) { document.title='step '+total+' '+document.title+' '+String(error).slice(0,80); }
                """
                init='const W=%d,H=%d,tests=%s;'%(w,h,json.dumps(values))
                source.write_text('<!doctype html><html><head><style>'+style+'</style></head><body>'+nodes+
                                  '<script>'+init+code+'</script></body></html>')
                command=['./build/lilt','--js-engine',engine,'--enable-local-scripts','--dump',
                         '--width',str(w),'--height',str(h),'--screenshot',str(png),str(source)]
                r=subprocess.run(command,capture_output=True,text=True,timeout=6)
                if r.returncode or 'title="verified"' not in r.stdout or 'scripts=1 errors=0' not in r.stdout:
                    raise RuntimeError((engine,w,h,r.returncode,r.stdout[:330],r.stderr[:140]))
                with Image.open(png) as image:
                    if image.size!=(w,h):raise ValueError("wrong output size")
                    for i,(query,yes) in enumerate(values):
                        pixel=image.getpixel((4,4+i*8))[:3]
                        if pixel!=((0,255,0) if yes else (255,0,0)):
                            raise ValueError((engine,w,h,query,pixel,yes))
            inactive=['./build/lilt','--js-engine',engine,'--dump','--screenshot',str(png),str(source)]
            offline=subprocess.run(inactive,capture_output=True,text=True,timeout=6)
            if offline.returncode or 'scripts=0 errors=0' not in offline.stdout:
                raise RuntimeError(('inactive script path',engine,offline.returncode))
            with Image.open(png) as image:
                for i,(query,_) in enumerate(criteria):
                    if query not in ('(scripting: enabled)','(scripting: none)'):continue
                    pixel=image.getpixel((4,4+i*8))[:3]
                    if pixel!=((0,255,0) if 'none' in query else (255,0,0)):
                        raise ValueError(('script-off media query',engine,query,pixel))
            print('PASS',engine,len(sizes),'viewport sizes,',len(sizes)*len(criteria),'paired JS/CSS color checks')
if __name__=='__main__':main()
