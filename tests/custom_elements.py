#!/usr/bin/python3
"""Autonomous custom element reaction checks without external resources."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
import time

cases={
"base-interfaces":"""
    ok(document instanceof Node&&document.body instanceof HTMLElement&&document.body instanceof Element);
    ok(player instanceof HTMLElement&&player.nodeType===Node.ELEMENT_NODE);
    ok(player.localName==='clip-player'&&player.prefix===null&&player.nodeName==='CLIP-PLAYER');
    ok(player.namespaceURI==='http://www.w3.org/1999/xhtml'&&document.createElement('video') instanceof HTMLElement);
    ok(customElements instanceof CustomElementRegistry&&window.customElements===customElements);pass();
""",
"registry":"""
    class Panel extends HTMLElement{}
    ok(customElements.get('clip-panel')===undefined&&customElements.getName(Panel)===null);
    customElements.define('clip-panel',Panel);
    ok(customElements.get('clip-panel')===Panel&&customElements.getName(Panel)==='clip-panel');
    ok(customElements.get('CLIP-PANEL')===undefined);pass();
""",
"invalid-names":"""
    for(const name of ['Camel-Case','nohyphen','font-face','annotation-xml','0-a','a~b-','-start','u- x','a-b/']){
      throws('SyntaxError',()=>customElements.define(name,class extends HTMLElement{}));
    }
    for(const name of ['a-','a.b-c','item-panel','x-β','art-木','clip-1']){
      const C=class extends HTMLElement{};customElements.define(name,C);ok(customElements.get(name)===C);
    }
    pass();
""",
"illegal-constructors":"""
    throws('TypeError',()=>new HTMLElement());throws('TypeError',()=>new Element());
    throws('TypeError',()=>new class extends HTMLElement{}());
    throws('TypeError',()=>customElements.define('no-class',()=>{}));
    throws('TypeError',()=>customElements.define('no-class',class extends HTMLElement{static get observedAttributes(){throw Error('unexpected')} get connectedCallback(){return 2}}));
    throws('TypeError',()=>CustomElementRegistry.prototype.get.call({},'clip-player'));pass();
""",
"duplicate-registration":"""
    class P extends HTMLElement{}
    customElements.define('origin-p',P);
    throws('NotSupportedError',()=>customElements.define('origin-p',class extends HTMLElement{}));
    throws('NotSupportedError',()=>customElements.define('second-p',P));
    throws('NotSupportedError',()=>customElements.define('built-in',class extends HTMLElement{},{extends:'button'}));
    pass();
""",
"when-defined":"""
    let a=customElements.whenDefined('later-box'),b=customElements.whenDefined('later-box');
    ok(a===b);class C extends HTMLElement{}
    customElements.define('later-box',C);
    let c=customElements.whenDefined('later-box');
    ok(a!==c);
    Promise.all([a,b,c]).then(all=>{ok(all.every(v=>v===C));pass()});
""",
"when-invalid":"""
    customElements.whenDefined('nope').then(fail,e=>{ok(e.name==='SyntaxError');pass()});
""",
"upgrade-order":"""
    let log=[];
    class Clip extends HTMLElement{
        static get observedAttributes(){return ['data-mode']}
        constructor(){super();ok(this===player&&this.localName==='clip-player');log.push('new')}
        attributeChangedCallback(n,old,v,ns){ok(n==='data-mode'&&ns===null&&old===null);log.push(v)}
        connectedCallback(){ok(this.isConnected);log.push('on')}
        disconnectedCallback(){ok(!this.isConnected);log.push('off')}
    }
    customElements.define('clip-player',Clip);
    ok(player instanceof Clip);player.remove();document.body.append(player);
    ok(log.join('|')==='new|initial|on|off|on');pass();
""",
"direct-construction":"""
    class Card extends HTMLElement{constructor(){super();this.ready=1}}
    customElements.define('note-card',Card);
    const one=new Card(),two=document.createElement('NOTE-CARD');
    ok(one!==two&&one.ready===1&&two.ready===1&&one.ownerDocument===document&&two.ownerDocument===document);
    ok(one instanceof Card&&two instanceof Card&&one instanceof HTMLElement&&two instanceof Element&&one instanceof Node);
    ok(one.tagName==='NOTE-CARD'&&one.localName==='note-card'&&!one.isConnected);pass();
""",
"detached-upgrade":"""
    let log=[];const outer=document.createElement('section');let piece=document.createElement('test-piece');outer.append(piece);
    class Part extends HTMLElement{constructor(){super();log.push('init')}connectedCallback(){log.push('enter')}}
    customElements.define('test-piece',Part);ok(!log.length&&!(piece instanceof Part));
    customElements.upgrade(outer);customElements.upgrade(outer);
    ok(piece instanceof Part&&log.join()==='init');document.body.append(outer);
    ok(log.join()==='init,enter');pass();
""",
"attributes":"""
    let log=[];
    class Item extends HTMLElement{
        static get observedAttributes(){return ['title','lang','mode','hidden']}
        attributeChangedCallback(n,old,v,ns){ok(this.getAttributeNS(ns,n)===v);log.push([n,old,v,ns])}
    }
    customElements.define('item-chip',Item);let item=new Item();
    item.title='hello';item.title='hello';item.lang='en';item.className='ignored';
    item.setAttributeNS('urn:demo','q:mode','quiet');item.removeAttributeNS('urn:demo','mode');
    item.toggleAttribute('hidden');item.toggleAttribute('hidden');
    ok(log.length===7&&log[1][1]==='hello'&&log[2][0]==='lang'&&log[3][3]==='urn:demo'&&log[4][2]===null);
    ok(log[5][2]===''&&log[6][1]==='');pass();
""",
"observer-before-vs-after":"""
    let s=[];
    new MutationObserver(r=>{ok(s.join()==='sync,later'&&r.length===1);pass()}).observe(player,{attributeFilter:['title']});
    customElements.define('clip-player',class extends HTMLElement{
        static get observedAttributes(){return ['title']}attributeChangedCallback(){s.push('sync')}
    });
    player.title='ready';s.push('later');
""",
"subtree":"""
    let log=[];const wrap=document.createElement('div');
    class K extends HTMLElement{connectedCallback(){log.push('+'+this.id)}disconnectedCallback(){log.push('-'+this.id)}}
    customElements.define('player-key',K);
    const p=new K(),q=new K();p.id='outer';q.id='inner';p.append(q);wrap.append(p);
    document.body.append(wrap);wrap.remove();
    ok(log.join()==='+outer,+inner,-outer,-inner');pass();
""",
"move":"""
    let log=[];customElements.define('clip-player',class extends HTMLElement{
      connectedCallback(){log.push('+')}disconnectedCallback(){log.push('-')}});
    let parent=document.createElement('div');document.body.append(parent);parent.append(player);
    ok(log.join('')==='+-+');pass();
""",
"clone":"""
    let s=[];class VideoPanel extends HTMLElement{
        static get observedAttributes(){return ['data-mode']}
        constructor(){super();s.push('new')}
        attributeChangedCallback(n,old,v){s.push(v)}
        connectedCallback(){s.push('+')}
    }
    customElements.define('clip-player',VideoPanel);let copy=player.cloneNode(true);
    ok(copy instanceof VideoPanel&&copy!==player&&s.join()==='new,initial,+,new,initial');
    player.append(copy);ok(s.join()==='new,initial,+,new,initial,+');pass();
""",
"nested-callbacks":"""
    const result=[];
    class Child extends HTMLElement{connectedCallback(){result.push('child')}}
    class Parent extends HTMLElement{connectedCallback(){result.push('before');this.append(new Child());result.push('after')}}
    customElements.define('frame-child',Child);customElements.define('clip-player',Parent);
    ok(result.join()==='before,child,after');pass();
""",
"reaction-errors":"""
    const seen=[];window.addEventListener('error',e=>{e.preventDefault();seen.push('caught')});
    class Bad extends HTMLElement{connectedCallback(){throw Error('fixture')}}
    customElements.define('clip-player',Bad);
    ok(player instanceof Bad&&seen.join()==='caught');pass();
""",
"getters-and-reentry":"""
    let calls=0;
    class Reenter extends HTMLElement{
       static get observedAttributes(){
         calls++;throws('NotSupportedError',()=>customElements.define('during-read',class extends HTMLElement{}));
         return ['title']
       }
       attributeChangedCallback(){calls++}
    }
    customElements.define('clip-player',Reenter);player.title='x';
    ok(calls===2&&customElements.get('during-read')===undefined);pass();
""",
"native-html-constructor":"""
    customElements.define('shell-host',HTMLElement);
    throws('TypeError',()=>new HTMLElement());
    class Valid extends HTMLElement{}
    customElements.define('shell-panel',Valid);
    ok(new Valid() instanceof HTMLElement);pass();
""",
"queued-attribute-reactions":"""
    const trace=[];
    class Stage extends HTMLElement{
       static observedAttributes=['id','data-mode','role'];
       connectedCallback(){trace.push('attach')}
       attributeChangedCallback(k,old,now){
         trace.push(k+'='+now);
         if(k==='id'){this.setAttribute('role','button');trace.push('return')}
       }
    }
    customElements.define('clip-player',Stage);
    ok(trace.join()==='id=player,data-mode=initial,attach,role=button,return');pass();
""",
"attribute-ownership":"""
    const first=player.getAttributeNode('ID'),second=document.createAttribute('Id');
    ok(first===player.attributes[0]&&first instanceof Attr&&first instanceof Node);
    ok(first.ownerDocument===document&&first.ownerElement===player&&first.nodeType===2);
    ok(first.value==='player'&&second.ownerElement===null&&second.value==='');
    second.textContent='stage';
    ok(player.setAttributeNode(second)===first&&first.ownerElement===null&&first.value==='player');
    ok(second===player.getAttributeNodeNS(null,'id')&&second.value==='stage'&&player.id==='stage');
    const sibling=document.createElement('section');
    throws('InUseAttributeError',()=>sibling.setAttributeNode(second));
    throws('NotFoundError',()=>sibling.removeAttributeNode(second));
    ok(player.setAttributeNode(second)===second);
    player.id='next';
    ok(second.nodeValue==='next');
    ok(player.removeAttributeNode(second)===second&&player.id===''&&second.ownerElement===null);
    ok(sibling.setAttributeNode(first)===null&&sibling.id==='player');pass();
""",
"attribute-namespace-and-cloning":"""
    let logs=[];
    class View extends HTMLElement{
      static observedAttributes=['state'];
      attributeChangedCallback(name,a,b,ns){logs.push([name,a,b,ns]);}
    }
    customElements.define('clip-player',View);
    const ns='urn:player',attr=document.createAttributeNS(ns,'media:state');attr.value='idle';
    ok(attr.prefix==='media'&&attr.localName==='state'&&attr.namespaceURI===ns);
    ok(player.setAttributeNodeNS(attr)===null&&attr.ownerElement===player);
    attr.nodeValue='ready';ok(player.getAttributeNS(ns,'state')==='ready');
    ok(player.getAttributeNodeNS(ns,'state')===attr);
    player.removeAttributeNS(ns,'state');
    ok(attr.ownerElement===null&&attr.value==='ready'&&player.getAttributeNodeNS(ns,'state')===null);
    const cloned=attr.cloneNode();
    ok(cloned!==attr&&cloned.value==='ready'&&cloned.ownerElement===null&&cloned.namespaceURI===ns);
    ok(JSON.stringify(logs)===JSON.stringify([['state',null,'idle',ns],['state','idle','ready',ns],['state','ready',null,ns]]));
    throws('NamespaceError',()=>document.createAttributeNS(null,'p:x'));
    throws('InvalidCharacterError',()=>document.createAttribute('space here'));
    pass();
""",
"attribute-reentry-and-compaction":"""
    const mode=player.getAttributeNode('data-mode');player.removeAttribute('id');
    ok(mode===player.attributes[0]);
    const copy=player.cloneNode();
    ok(copy.getAttributeNode('data-mode')!==mode);
    const sibling=document.createElement('section');
    mode.value={toString(){
        player.removeAttributeNode(mode);sibling.setAttributeNode(mode);return 'updated';
    }};
    ok(mode.ownerElement===sibling&&sibling.getAttribute('data-mode')==='updated');
    ok(copy.getAttribute('data-mode')==='initial'&&!player.hasAttribute('data-mode'));
    pass();
""",
}
prefix="""<!doctype html><html><head><title>pending</title></head>
<body><clip-player id="player" data-mode="initial"></clip-player><script>
function pass(){if(document.title!=='failed')document.title='pass'}
function fail(){document.title='failed';throw Error('custom element assertion')}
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
print(f"{len(cases)} local custom element checks: {time.monotonic()-start:.3f}s")
