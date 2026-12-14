"""Local prototype, construction and shared getter checks. Not WPT."""
from pathlib import Path
import subprocess,tempfile,time
SETUP="""
const d=document,b=d.body,q=d.createElement('div'),t=d.createTextNode('hello');
const proto=Object.getPrototypeOf;
function eq(x,y){ if(x!==y)throw Error('mismatch') }
function tagged(x,k){eq(Object.prototype.toString.call(x),'[object '+k+']')}
function type(f){try{f()}catch(e){eq(e.name,'TypeError');return}throw Error('missing TypeError')}
"""
CASES={
'window':"""eq(window,globalThis);eq(self,window);eq(window.parent,window);eq(window.top,window);eq(document.getElementById('parent')!==window.parent,true);
    eq(d.defaultView,window);eq(window instanceof Window,true);eq(window instanceof EventTarget,true);tagged(window,'Window');""",
'navigator':"""eq(navigator instanceof Navigator,true);tagged(navigator,'Navigator');eq(typeof navigator.userAgent,'string');""",
'document':"""eq(d instanceof HTMLDocument,true);eq(d instanceof Document,true);eq(d instanceof Node,true);
    eq(d.constructor,HTMLDocument);eq(d.ownerDocument,null);eq(d.textContent,null);eq(d.nodeValue,null);
    eq(d.parentNode,null);eq(d.isConnected,true);eq(d.firstElementChild,d.documentElement);""",
'empty document':"""const x=new Document();eq(x instanceof Document,true);eq(x instanceof HTMLDocument,false);
    eq(x.documentElement,null);eq(x.ownerDocument,null);eq(x.defaultView,null);eq(x.createElement('div').ownerDocument,x);""",
'html document':"""const x=d.implementation.createHTMLDocument('t');eq(x instanceof HTMLDocument,true);
    eq(x.documentElement instanceof HTMLHtmlElement,true);eq(x.body instanceof HTMLBodyElement,true);
    eq(x.head instanceof HTMLHeadElement,true);eq(x.defaultView,null);eq(x.cloneNode(true) instanceof HTMLDocument,true);""",
'ctor inheritance':"""eq(proto(Document),Node);eq(proto(HTMLDocument),Document);eq(proto(Element),Node);
    eq(proto(HTMLElement),Element);eq(proto(DocumentFragment),Node);eq(proto(HTMLTitleElement),HTMLElement);""",
'html identity':"""for(const [n,C] of [['a',HTMLAnchorElement],['script',HTMLScriptElement],['title',HTMLTitleElement],
    ['img',HTMLImageElement],['canvas',HTMLCanvasElement],['style',HTMLStyleElement],['textarea',HTMLTextAreaElement],
    ['iframe',HTMLIFrameElement],['link',HTMLLinkElement],['th',HTMLTableCellElement],['h6',HTMLHeadingElement]]){
    const v=d.createElement(n);eq(v instanceof C,true);tagged(v,C.name);eq(v.cloneNode(false) instanceof C,true);
    eq(v instanceof HTMLElement,true);eq(v.constructor,C);eq(v instanceof EventTarget,true)}""",
'nonconstructible':"""for(const C of [Window,Navigator,HTMLDocument,HTMLIFrameElement,HTMLScriptElement,HTMLStyleElement,
    HTMLBodyElement,HTMLImageElement,HTMLCanvasElement,HTMLAnchorElement,HTMLHeadingElement])type(()=>new C());""",
'inherited selectors':"""eq(d.querySelector,Document.prototype.querySelector);eq(q.querySelector,Element.prototype.querySelector);
    eq(d.getElementById,Document.prototype.getElementById);eq(Element.prototype.matches.call(b,'body'),true);
    eq(Document.prototype.querySelector.call(d,'body'),b);eq(b.hasOwnProperty('querySelectorAll'),false);""",
'shared element methods':"""eq(b.appendChild,Node.prototype.appendChild);eq(q.appendChild,b.appendChild);
    eq(b.getBoundingClientRect,Element.prototype.getBoundingClientRect);eq(b.click,HTMLElement.prototype.click);
    eq(b.append,Element.prototype.append);eq(b.remove,Element.prototype.remove);
    eq(Node.prototype.appendChild.call(q,t),t);eq(t.parentNode,q);
    eq(Node.prototype.removeChild.call(q,t),t);eq(t.parentNode,null);""",
'shared text getter':"""const x=Object.getOwnPropertyDescriptor(Node.prototype,'textContent');
    x.set.call(q,'yes');eq(q.firstChild.data,'yes');eq(x.get.call(q),'yes');eq(x.get.call(d),null);
    x.set.call(d,'unused');eq(d.textContent,null);eq(q.hasOwnProperty('textContent'),false);""",
'siblings':"""const l=d.createElement('span'),r=d.createElement('em');q.append(l,t,r);
    eq(t.previousElementSibling,l);eq(t.nextElementSibling,r);eq(q.firstElementChild,l);
    eq(q.childNodes.length,3);eq(q.children.length,2);eq(t.ownerDocument,d);eq(q.lastChild,r);""",
'data operations':"""eq(t.replaceData,CharacterData.prototype.replaceData);t.replaceData(1,3,'i');eq(t.data,'hio');eq(t.length,3);""",
'correct receivers':"""type(()=>Document.prototype.createElement.call(q,'b'));
    type(()=>Document.prototype.createAttribute.call({},'id'));type(()=>Node.prototype.appendChild.call({},q));
    type(()=>Object.getOwnPropertyDescriptor(Document.prototype,'body').get.call(q));
    type(()=>Object.getOwnPropertyDescriptor(Node.prototype,'textContent').get.call({}));""",
'fragments':"""const r=new DocumentFragment();eq(r.ownerDocument,d);r.append(q,t);
    eq(r.firstChild,q);eq(r.firstElementChild,q);eq(r.querySelector('div'),q);eq(r.children.length,1);eq(r.lastChild,t);
    b.appendChild(r);eq(r.hasChildNodes(),false);eq(t.parentNode,b);""",
'custom inheritance':"""class Chip extends HTMLElement{connectedCallback(){this.append('ready')}}
    customElements.define('lilt-chip',Chip);let x=d.createElement('lilt-chip');b.append(x);
    eq(x instanceof Chip,true);eq(x instanceof HTMLElement,true);eq(x.textContent,'ready');""",
'parser':"""eq(d.documentElement instanceof HTMLHtmlElement,true);eq(d.head instanceof HTMLHeadElement,true);
    eq(d.querySelector('title') instanceof HTMLTitleElement,true);eq(b.firstElementChild instanceof HTMLParagraphElement,true);
    eq(d.body instanceof HTMLBodyElement,true);eq(d.head.ownerDocument,d);""",
'fragment owner':"""const x=d.implementation.createHTMLDocument('View');let r=x.createDocumentFragment();
    r.append(x.createElement('i'));eq(r.firstChild.ownerDocument,x);eq(r.ownerDocument,x);eq(r.parentElement,null);"""
}
with tempfile.TemporaryDirectory() as folder:
    doc=Path(folder)/'trial.html';start=time.monotonic()
    failures=[]
    for name,source in CASES.items():
        doc.write_text('<!doctype html><html><head><title>before</title></head><body><p id=parent>Parser text</p><script>'+SETUP+source+';document.title="OK"</script></body></html>')
        p=subprocess.run(['./build/lilt','--enable-local-scripts','--dump',str(doc)],text=True,capture_output=True,timeout=4)
        if p.returncode or 'title="OK"' not in p.stdout or 'scripts=1 errors=0 ' not in p.stdout:
            failures.append((name,p.returncode,p.stdout[:130],p.stderr[:100]))
    if failures:
        print('FAILED',len(failures),[r[0] for r in failures])
        raise RuntimeError(failures[0])
    print('PASS',len(CASES),'prototype/constructor checks, %.3fs'%(time.monotonic()-start))
