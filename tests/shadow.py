#!/usr/bin/python3
"""Worker-only shadow, composition and event controls for the player."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
import time

cases={
"slot-order":"""
    root.innerHTML='<slot name="x"></slot><slot name="x"></slot><slot></slot>';
    const a=el('i'),b=el('em'),txt=new Text('q');a.slot=b.slot='x';host.append(a,b,txt);
    const s=root.firstChild;
    ok(s.assignedNodes().join()=== [a,b].join()&&txt.assignedSlot===root.lastChild);
    host.insertBefore(b,a);ok(s.assignedNodes()[0]===b&&s.assignedNodes()[1]===a);
    s.remove();ok(!s.assignedNodes().length&&a.assignedSlot===root.firstChild);
    a.slot='';ok(a.assignedSlot===root.lastChild&&root.lastChild.assignedElements()[0]===a);pass();
""",
"slot-change":"""
    const s=root.appendChild(el('slot'));let n=0;
    root.addEventListener("slotchange",ev=>{ok(ev.target===s&&!ev.composed&&ev.bubbles);n++});
    host.addEventListener("slotchange",fail);
    const a=host.appendChild(el('i'));a.slot='absent';a.removeAttribute('slot');
    ok(n===0&&a.assignedSlot===s);
    Promise.resolve().then(()=>{ok(n===1);a.remove()}).then(()=>{ok(n===2);pass()});
""",
"manual-order":"""
    const x=host.appendChild(el('div')),u=el('p'),v=el('i'),w=document.createTextNode('w');
    x.append(u,v,w);
    const r=x.attachShadow({mode:'open',slotAssignment:'manual'}),s=el('slot'),b=el('slot');r.append(s,b);
    ok(!s.assignedNodes().length);s.assign(v,w,u,v);ok(s.assignedNodes().length===3);
    ok(s.assignedNodes()[0]===v&&s.assignedNodes()[1]===w&&s.assignedElements()[1]===u);
    b.assign(v);ok(v.assignedSlot===b&&s.assignedNodes()[0]===w);
    throws('TypeError',()=>b.assign(new Comment('not slottable')));
    b.assign();ok(v.assignedSlot===null);pass();
""",
"nested-fallback":"""
    root.innerHTML='<slot><slot name="x"><span>base</span>!</slot></slot>';
    const s=root.firstChild,t=s.firstChild;
    ok(s.assignedNodes().length===0&&s.assignedNodes({flatten:true}).length===2);
    ok(s.assignedElements({flatten:true})[0]===t.firstChild);
    const b=host.appendChild(el('b'));b.slot='x';ok(s.assignedNodes({flatten:true})[0]===b);
    const a=host.appendChild(new Text('simple'));ok(s.assignedNodes({flatten:true})[0]===a);pass();
""",
"root-identity":"""
    ok(root instanceof ShadowRoot&&root instanceof DocumentFragment&&root.ownerDocument===document);
    ok(root.host===host&&host.shadowRoot===root&&root.parentNode===null);
    ok(root.isConnected&&root.getRootNode()===root&&root.getRootNode({composed:true})===document);
    ok(!document.contains(root)&&!host.contains(root));
    root.innerHTML='<i id="inside">ok</i>';
    ok(root.getElementById('inside')===root.firstChild&&document.getElementById('inside')===null);
    ok(root.firstChild.parentNode===root&&root.firstChild.parentElement===null);pass();
""",
"cycles":"""
    const a=root.appendChild(el('span'));
    throws('HierarchyRequestError',()=>a.appendChild(host));
    throws('HierarchyRequestError',()=>host.appendChild(root));
    throws('NotSupportedError',()=>document.importNode(root,true));
    throws('NotSupportedError',()=>root.cloneNode(false));
    ok(a.parentNode===root&&host.isConnected);pass();
""",
"disconnected":"""
    const order=[];
    customElements.define('mini-panel',class extends HTMLElement{
       connectedCallback(){order.push('in')}
       disconnectedCallback(){order.push('out')}
    });
    const comp=root.appendChild(el('mini-panel'));
    host.remove();ok(!comp.isConnected&&comp.getRootNode({composed:true})===host);
    document.body.appendChild(host);ok(comp.isConnected&&order.join()==='in,out,in');pass();
""",
"event-retarget":"""
    const a=root.appendChild(el('span'));let log='';
    root.addEventListener('probe',e=>{ok(e.target===a&&e.composedPath()[0]===a);log+='s'});
    host.addEventListener('probe',e=>{ok(e.target===host&&e.eventPhase===2);log+='h'});
    document.addEventListener('probe',e=>{ok(e.target===host&&e.composedPath()[1]===root);log+='d'});
    const local=new Event('probe',{bubbles:true});a.dispatchEvent(local);
    ok(log==='s'&&local.target===null);
    const shared=new Event('probe',{bubbles:true,composed:true});a.dispatchEvent(shared);
    ok(log==='sshd'&&shared.target===host&&shared.composedPath().length===0);pass();
""",
"event-capture":"""
    const a=root.appendChild(el('span'));let trace='';
    host.addEventListener('probe',e=>{ok(e.target===host&&e.eventPhase===2);trace+='c'},true);
    root.addEventListener('probe',e=>{ok(e.target===a);trace+='r'},true);
    a.addEventListener('probe',e=>{ok(e.target===a);trace+='x'});
    host.addEventListener('probe',e=>{ok(e.target===host&&e.eventPhase===2);trace+='h'});
    document.addEventListener('probe',fail);
    a.dispatchEvent(new CustomEvent('probe',{composed:true}));ok(trace==='crxh');pass();
""",
"event-closed":"""
    const outside=host.appendChild(el('section'));
    const hidden=outside.attachShadow({mode:'closed'}),item=hidden.appendChild(el('span'));
    let n=0;
    hidden.addEventListener('probe',e=>{ok(e.target===item&&e.composedPath()[0]===item);n++});
    document.addEventListener('probe',e=>{
        const p=e.composedPath();ok(p[0]===outside&&p.indexOf(item)<0&&p.indexOf(hidden)<0&&e.target===outside);n++;
    });
    item.dispatchEvent(new Event('probe',{bubbles:true,composed:true}));ok(n===2);pass();
""",
"event-slot":"""
    const s=root.appendChild(el('slot')),b=host.appendChild(el('button'));let log='';
    root.addEventListener('probe',e=>{ok(e.target===b&&e.composedPath()[1]===s);log+='r'});
    host.addEventListener('probe',e=>{ok(e.target===b);log+='h'});
    b.dispatchEvent(new Event('probe',{bubbles:true}));ok(log==='rh');pass();
""",
"declarative":"""
    const d=document.getElementById('declarative'),r=d.shadowRoot,inner=r.firstChild;
    ok(inner.localName==='span'&&inner.isConnected&&inner.getRootNode()===r);
    ok(document.getElementById('marker')===null&&!('marker' in window));
    ok(d.childNodes.length===1&&r.lastChild.assignedNodes()[0]===d.firstChild);
    throws('NotSupportedError',()=>d.attachShadow({mode:'closed'}));
    ok(d.attachShadow({mode:'open'})===r&&r.childNodes.length===0&&!inner.isConnected);
    throws('NotSupportedError',()=>d.attachShadow({mode:'open'}));pass();
""",
"clone-scope":"""
    const h=el('div'),r=h.attachShadow({mode:'open',clonable:true,delegatesFocus:true});
    r.innerHTML='<slot></slot><b><i>inner</i></b>';h.appendChild(new Text('slot'));
    const cp=h.cloneNode(false);ok(cp.childNodes.length===0&&cp.shadowRoot!==r&&cp.shadowRoot.clonable);
    ok(cp.shadowRoot.delegatesFocus&&cp.shadowRoot.lastChild.firstChild.localName==='i');
    const deep=document.importNode(h,true);
    ok(deep.shadowRoot.firstChild.assignedNodes()[0]===deep.firstChild);
    ok(!host.cloneNode(true).shadowRoot);pass();
""",
"root-text":"""
    const h=el('section'),r=h.attachShadow({mode:'open',clonable:true});
    r.textContent='early';ok(r.firstChild instanceof Text&&r.firstChild.data==='early');
    const copy=h.cloneNode(false);ok(copy.shadowRoot.textContent==='early');
    h.shadowRoot.textContent='changed';ok(copy.shadowRoot.textContent==='early');
    root.textContent='paint';ok(root.innerHTML==='paint');pass();
""",
"scope-selector":"""
    const child=root.appendChild(el('section'));child.className='top';
    ok(root.querySelector('* > .top')===null&&!child.matches('* > .top'));
    ok(child.closest('div')===null&&child.closest('*')===child);
    ok(child.closest(':not(section)')===null);
    ok(root.querySelector('.top')===child);pass();
""",
"normalize":"""
    const s=root.appendChild(el('slot')),x=new Text('a'),y=new Text('b');host.append(x,y);
    ok(s.assignedNodes().length===2);
    host.normalize();ok(s.assignedNodes().length===1&&s.assignedNodes()[0]===x&&x.data==='ab');
    ok(y.assignedSlot===null&&y.parentNode===null);pass();
""",
"mixed-text":"""
    const h=document.getElementById('mixed'),r=h.attachShadow({mode:'open'}),s=r.appendChild(el('slot'));
    const a=s.assignedNodes();ok(a.length===3&&a[0].data==='a'&&a[1].localName==='i'&&a[2].data==='z');
    ok(a[0].nextSibling===a[1]&&a[2].previousSibling===a[1]);pass();
""",
"event-detach":"""
    const child=root.appendChild(el('i')),evt=new Event('ready',{bubbles:true});
    child.addEventListener('ready',()=>child.remove());let n=0;
    root.addEventListener('ready',e=>{ok(e.target===child&&e.composedPath()[1]===root);n++});
    child.dispatchEvent(evt);ok(n===1&&evt.target===null);pass();
""",
"fallback-queue":"""
    const s=root.appendChild(el('slot'));let log='';
    const ob=new MutationObserver(()=>{log+='m'});
    ob.observe(s,{childList:true});s.addEventListener('slotchange',()=>{log+='s'});
    s.append('text');s.append(el('i'));ok(!s.assignedNodes().length);
    Promise.resolve().then(()=>{ok(log==='ms');host.appendChild(el('b'))})
           .then(()=>{ok(log==='mss');s.append(el('b'))}).then(()=>{ok(log==='mssm');pass()});
""",
"inert-parser":"""
    const detached=new DOMParser().parseFromString('<div id="target"><i>x</i></div>','text/html');
    ok(detached!==document&&detached.defaultView===null&&detached.getElementById('target').firstChild.textContent==='x');
    ok(detached.getElementById('target').ownerDocument===detached);
    ok(document.getElementById('target')===null);pass();
""",
}
prefix="""<!doctype html><html><head><title>start</title></head><body>
<section id="declarative"><template shadowrootmode="open"><span id="marker">inside</span><slot></slot></template><i>light</i></section>
<div id="mixed">a<i>middle</i>z</div><div id="host"></div>
<script>
const host=document.getElementById('host'),root=host.attachShadow({mode:'open'});
function el(tag){return document.createElement(tag)}
function pass(){if(document.title!=='failed')document.title='pass'}
function fail(){document.title='failed';throw Error('component assertion')}
function ok(v){if(!v)fail()}
function throws(name,f){try{f()}catch(e){ok(e.name===name);return}fail()}
"""
start=time.monotonic()
with TemporaryDirectory(dir="tmp") as td:
    page=Path(td)/"panel.html"
    failed=[]
    for key,source in cases.items():
        page.write_text(prefix+source+"</script></body></html>",encoding="utf-8")
        r=run(["./build/lilt","--dump","--enable-local-scripts",str(page)],text=True,capture_output=True,timeout=5)
        if r.returncode or 'title="pass"' not in r.stdout or 'scripts=1 ' not in r.stdout or 'errors=0 ' not in r.stdout:
            failed.append(key)
            print("FAIL",key,r.returncode,r.stdout[:260],r.stderr[:120])
    if failed:
        raise SystemExit(f"{len(failed)} errors: "+", ".join(failed))
print(f"{len(cases)} local shadow checks: {time.monotonic()-start:.3f}s")
# Independent pixel controls: a match cannot consist of two blank pages,
# and red fallback/unassigned paint must disappear from the publication.
from PIL import Image
colors=['#19506a','#38b476','#e6b550']
def swatch(color,attrs=''):
    return f'<section {attrs} style="width:24px;height:20px;background-color:{color}"></section>'

def paint_case(path,body,script):
    path.write_text('<!doctype html><html><head><title>start</title></head>'
                    '<body style="margin:0;padding:0;background:white">'+body+
                    '<script>'+script+';document.title="pixels";</script></body></html>',encoding='utf-8')
    png=path.with_suffix('.png')
    r=run(['./build/lilt','--dump','--enable-local-scripts','--screenshot',str(png),str(path)],
          text=True,capture_output=True,timeout=5)
    if r.returncode or 'title="pixels"' not in r.stdout or 'errors=0 ' not in r.stdout:
        raise SystemExit(f"shadow pixels unavailable: {path.stem} {r.stdout[:180]}")
    with Image.open(png) as im:
        pixels=im.convert('RGB')
        if pixels.width<80 or pixels.height<80:
            raise SystemExit("unexpected dimensions")
        for y in range(80):
            for x in range(80):
                expected=bytes.fromhex(colors[y//20][1:]) if x<24 and y<60 else b'\xff\xff\xff'
                if pixels.getpixel((x,y)) != tuple(expected):
                    raise SystemExit(f"{path.stem} pixel {x},{y}: {pixels.getpixel((x,y))}, wanted {tuple(expected)}")
        if any(c==(255,0,0) for _,c in pixels.getcolors(1000) or []):
            raise SystemExit(f"{path.stem} leaked suppressed red paint")
        return pixels.tobytes()

def slot(name,fallback):
    return '<slot name="'+name+'" style="display:block">'+fallback+'</slot>'
rejected=swatch('#ff0000')
with TemporaryDirectory(dir="tmp") as td:
    root=Path(td)
    expected=paint_case(root/'reference.html',''.join(swatch(x)for x in colors),'')
    for mode in ('open','closed'):
        body=('<div><template shadowrootmode="'+mode+'">'+swatch(colors[0])+slot('named',rejected)+
              slot('',rejected)+'</template>'+swatch(colors[2])+swatch('#ff0000','slot="unmatched"')+
              swatch(colors[1],'slot="named"')+'</div>')
        actual=paint_case(root/(mode+'.html'),body,'')
        if actual!=expected:raise SystemExit('mismatch '+mode)
    body=('<div id="app">'+swatch(colors[2])+swatch(colors[1])+rejected+'</div>')
    for manual in (False,True):
        script=("const h=document.getElementById('app');"
                "const r=h.attachShadow({mode:'open',slotAssignment:'"+('manual' if manual else 'named')+"'});"
                "r.innerHTML='"+swatch(colors[0])+slot("named",rejected)+slot("",rejected)+"';"
                "const kids=h.children;")
        script+=("r.children[1].assign(kids[1]);r.children[2].assign(kids[0]);"
                 if manual else "kids[1].slot='named';kids[2].slot='unknown';")
        actual=paint_case(root/('manual.html' if manual else 'ordinary.html'),body,script)
        if actual!=expected:raise SystemExit('mismatch dynamic')
    actual=paint_case(root/'fallback.html','<section><template shadowrootmode="open">'+
                      slot('', ''.join(swatch(x)for x in colors))+'</template></section>','')
    if actual!=expected:raise SystemExit('mismatch fallback')
print(f"Shadow paint: 5 projected layouts equal the independent three-color reference in {time.monotonic()-start:.3f}s")
