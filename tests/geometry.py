"""Local project-owned tests. No web access or WPT credit."""
from pathlib import Path
import subprocess,tempfile
SETUP=r"""
const target = document.getElementById('box');
const detached = document.createElement('div');
const empty = document.getElementById('empty');
const io=(opts)=>new IntersectionObserver(()=>{},opts);
function eq(v,w){ if(!Object.is(v,w))throw Error('assertion failure '+v+' vs '+w); }
function error(cb,kind){ try{cb()}catch(e){ eq(e.name,kind);return }throw Error('no error') }
"""
CASES={
'mutable':"""const r=new DOMRect(10,20,-8,-12);
 eq(r.x,10);eq(r.right,10);eq(r.bottom,20);eq(r.left,2);eq(r.top,8);r.width='1';eq(r.right,11);
 eq(r instanceof DOMRect,true);eq(r instanceof DOMRectReadOnly,true);
 eq(Object.getPrototypeOf(DOMRect),DOMRectReadOnly);eq(Object.prototype.toString.call(r),'[object DOMRect]');
""",
'immutable':"""const r=new DOMRectReadOnly(-1,-2,0,5);
 eq(r instanceof DOMRect,false);r.width=42;eq(r.width,0);
 eq(Object.keys(r).length,0);eq(r.top,-2);eq(r.bottom,3);
 const j=r.toJSON();j.x=1;eq(r.x,-1);eq(j.left,-1);eq(j.bottom,3);
""",
'dictionary':"""let v='';const r=DOMRect.fromRect({get width(){v+='w';return 23},get height(){v+='h';return null},get x(){v+='x';return '5'},get y(){v+='y';return 1}});
 eq(v,'hwxy');eq(r.width,23);eq(r.x,5);eq(r.height,0);eq(r.y,1);
 const copied=DOMRectReadOnly.fromRect(r);eq(copied.width,23);eq(copied instanceof DOMRect,false);
 eq(DOMRect.fromRect(null).height,0);error(()=>DOMRect.fromRect(1),'TypeError');
""",
'ordinary conversion':"""const r=new DOMRect(undefined,undefined,NaN,Infinity);
 eq(r.x,0);eq(r.y,0);eq(r.width,NaN);eq(r.height,Infinity);
 const getter=Object.getOwnPropertyDescriptor(DOMRectReadOnly.prototype,'x').get;
 error(()=>getter.call({}),'TypeError');
 error(()=>Object.getOwnPropertyDescriptor(DOMRect.prototype,'x').set.call(new DOMRectReadOnly(),2),'TypeError');
""",
'nonfinite':"""for(const Type of [DOMRect,DOMRectReadOnly]){
 const r=new Type(1,2,NaN,NaN);eq(r.left,NaN);eq(r.right,NaN);eq(r.top,NaN);eq(r.bottom,NaN);
 const t=r.toJSON();eq(t.left,NaN);eq(t.right,NaN);eq(t.top,NaN);eq(t.bottom,NaN);
 eq(new Type(1,2,-Infinity,0).right,1);
}""",
'subclass':"""class Box extends DOMRect{} const x=new Box(12);
 eq(x instanceof Box,true);eq(x instanceof DOMRect,true);eq(x.x,12);
 const y=DOMRect.fromRect(x);eq(y instanceof Box,false);eq(y.x,12);
""",
'initial layout':"""const r=target.getBoundingClientRect();
 eq(r.left,7);eq(r.top,18);eq(r.width,146);eq(r.height,76);
 eq(target.clientWidth,140);eq(target.clientHeight,70);eq(target.offsetWidth,146);
 eq(target.offsetHeight,76);eq(target.offsetLeft,7);eq(target.offsetTop,18);
 eq(scrollY,0);eq(pageYOffset,0);r.x=555;eq(target.getBoundingClientRect().x,7);
""",
'rect list':"""const q=target.getClientRects();eq(q instanceof DOMRectList,true);
 eq(q.length,1);eq(q.item(0),q[0]);eq(q.item(100),null);eq(q[0] instanceof DOMRect,true);
 eq([...q][0],q[0]);error(()=>q.item(),'TypeError');
 eq(empty.getClientRects().length,0);eq(empty.getBoundingClientRect().height,0);
 eq(detached.getClientRects().length,0);eq(detached.getBoundingClientRect().x,0);
""",
'observer defaults':"""const observer=io();
 eq(observer instanceof IntersectionObserver,true);eq(observer.root,null);
 eq(observer.rootMargin,'0px 0px 0px 0px');eq(observer.thresholds.join(','),'0');
 eq(Object.isFrozen(observer.thresholds),true);eq(observer.takeRecords().length,0);
 observer.observe(target);observer.observe(target);observer.disconnect();
 eq(observer.takeRecords().length,0);
""",
'thresholds':"""const observer=io({root:document,rootMargin:'-1px 2% 3px',threshold:[1,.5,0,.5]});
 eq(observer.root,document);eq(observer.thresholds.join(','),'0,0.5,0.5,1');
 eq(observer.rootMargin,'-1px 2% 3px 2%');
 eq(io({root:target,threshold:new Set([.25,0])}).thresholds.join(','),'0,0.25');
 eq(io({threshold:[]}).thresholds[0],0);
 eq(io({rootMargin:'10px 5%'}).rootMargin,'10px 5% 10px 5%');
""",
'absolute lengths':"""const observer=io({rootMargin:'1cm -1cm 1pt -1pt',scrollMargin:'1.8px -1.8px 1.8% -1.8%'});
 eq(observer.rootMargin,'37px -38px 1px -2px');eq(observer.scrollMargin,'1px -2px 1.8% -1.8%');
 eq(io({scrollMargin:'10Q'}).scrollMargin,'9px 9px 9px 9px');
 eq(io({rootMargin:'1IN 1PC'}).rootMargin,'96px 16px 96px 16px');
 eq(io({scrollMargin:' '}).scrollMargin,'0px 0px 0px 0px');
 eq(io().delay,0);eq(io().trackVisibility,false);
 for(const s of ['0','1vw','9','1 px','1px2px'])error(()=>io({scrollMargin:s}),'SyntaxError');
""",
'option errors':"""error(()=>io({root:{}}),'TypeError');error(()=>io({root:document.createTextNode('x')}),'TypeError');
 for(const s of ['10em','0px 1px 1px 1px 2px','9','px','1px2px'])error(()=>io({rootMargin:s}),'SyntaxError');
 for(const x of [-.1,1.001,[1,2]])error(()=>io({threshold:x}),'RangeError');
 error(()=>io({threshold:NaN}),'TypeError');error(()=>io({trackVisibility:true}),'NotSupportedError');
""",
'method contracts':"""const ob=new ResizeObserver(()=>{});
 eq(ob instanceof ResizeObserver,true);ob.observe(target);ob.observe(empty,{box:'device-pixel-content-box'});ob.unobserve(target);
 error(()=>ob.observe(empty,{box:'bad'}),'TypeError');error(()=>ob.observe(),'TypeError');
 error(()=>io().observe(document),'TypeError');error(()=>IntersectionObserver.prototype.observe.call(ob,target),'TypeError');
 error(()=>new ResizeObserver(4),'TypeError');error(()=>new IntersectionObserver(),'TypeError');ob.disconnect();
""",
'limits':"""error(()=>io({threshold:Array(33).fill(.5)}),'RangeError');
 const q=io();for(let i=0;i<64;i++)q.observe(document.createElement('div'));
 error(()=>q.observe(target),'RangeError');q.disconnect();q.observe(target);
 for(let i=1;i<16;i++)new ResizeObserver(()=>{});error(()=>new ResizeObserver(()=>{}),'RangeError');
"""
}
def main():
    with tempfile.TemporaryDirectory(dir='tmp') as t:
        p=Path(t)/'document.html'
        start="""<!doctype html><html><head><style>
body{margin:0;padding-top:18px;padding-left:7px}
#box{width:120px;height:50px;border:3px solid red;padding:10px}
#empty{display:none}
</style></head><body><div id="box"></div><div id="empty"></div><script>"""
        for name in ('quickjs','v8'):
            for label,src in CASES.items():
                p.write_text(start+SETUP+'try{'+src+';document.title="validated"}catch(e){document.title=String(e).slice(0,96)}</script></body></html>')
                r=subprocess.run(['./build/lilt','--dump','--js-engine',name,'--enable-local-scripts',str(p)],
                                  text=True,capture_output=True,timeout=7)
                if r.returncode or 'title="validated"' not in r.stdout or 'scripts=1 errors=0' not in r.stdout:
                    raise RuntimeError((name,label,r.returncode,r.stdout[:267],r.stderr[:110]))
            print("PASS",len(CASES),name,"geometry and registration controls")
if __name__=='__main__':main()
