#!/usr/bin/python3
"""Local inertness, document ownership, import and fragment parsing controls."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
import time

cases={
"parsed-scope":"""
    ok(source instanceof HTMLTemplateElement&&source.content instanceof DocumentFragment);
    ok(source.firstChild===null&&!source.hasChildNodes()&&source.content.hasChildNodes());
    ok(!source.content.isConnected&&source.isConnected);
    ok(source.content.querySelector('#panel')===panelNode&&source.content.getElementById('panel')===panelNode);
    ok(panelNode.textContent==='A & B'&&panelNode.getRootNode()===source.content);
    ok(source.getRootNode()===document&&document.contains(source)&&!document.contains(panelNode));
    ok(!document.getElementById('panel')&&typeof globalThis.panel==='undefined');pass();
""",
"shared-owners":"""
    const nested=source.content.querySelector('template'),inert=source.content.ownerDocument;
    ok(inert!==document&&inert.defaultView===null&&inert instanceof Document);
    ok(nested.ownerDocument===inert&&nested.content.ownerDocument===inert);
    ok(nested.content.firstChild.ownerDocument===inert);
    const second=document.createElement('template');
    ok(second.content.ownerDocument===inert&&second.content!==source.content);
    const fresh=document.implementation.createHTMLDocument('fresh');
    ok(fresh.createElement('template').content.ownerDocument!==inert);pass();
""",
"mixed-text-order":"""
    const f=document.getElementById('mixed').content;
    ok(f.childNodes.length===3&&f.firstChild.data==='one'&&f.lastChild.data==='three');
    ok(f.textContent==='onetwothree');
    const c=document.importNode(f,true);
    ok(c.ownerDocument===document&&c.textContent===f.textContent);
    host.appendChild(c);ok(!c.hasChildNodes()&&host.textContent==='onetwothree');pass();
""",
"deep-clone":"""
    const deep=source.cloneNode(true),shallow=source.cloneNode();
    ok(shallow.content!==source.content&&!shallow.content.hasChildNodes());
    ok(deep.content.firstChild!==panelNode);
    ok(deep.content.firstChild.ownerDocument===source.content.ownerDocument);
    deep.content.firstChild.id='alt';
    ok(panelNode.id==='panel'&&deep.content.querySelector('template').content.textContent==='Inside');pass();
""",
"append-and-clone":"""
    const copy=document.importNode(source.content,true);
    ok(!copy.isConnected&&copy.ownerDocument===document);
    ok(copy.querySelector('#panel')!==panelNode);
    host.appendChild(copy);
    ok(!copy.hasChildNodes()&&document.querySelector('#panel').isConnected);
    ok(source.content.firstChild===panelNode&&!panelNode.isConnected);
    ok(!document.querySelector('#inside')&&host.querySelector('template').content.querySelector('#inside').textContent==='Inside');pass();
""",
"no-script-execution":"""
    ok(typeof globalThis.inertExecution==='undefined'&&document.title==='pending');
    source.innerHTML='<script>globalThis.inertExecution=1<'+'/script><b>kept</b>';
    host.appendChild(document.importNode(source.content,true));
    ok(host.querySelector('b').textContent==='kept'&&typeof globalThis.inertExecution==='undefined');pass();
""",
"fragment-microtask":"""
    const r=new MutationObserver(()=>{});r.observe(host,{childList:true});
    host.innerHTML='<strong>A</strong><em>B</em>';
    const a=r.takeRecords();ok(a.length===1&&a[0].addedNodes.length===2&&a[0].removedNodes.length===0);
    host.innerHTML='<b>next</b>';
    const b=r.takeRecords();ok(b.length===1&&b[0].removedNodes.length===2&&b[0].addedNodes.length===1);pass();
""",
"html-round-trip":"""
    source.innerHTML='<article ID="primary" title="A &amp; B">Start<b>test</b>&#x1F535;</article>';
    const art=source.content.firstChild;
    ok(art.id==='primary'&&art.title==='A & B'&&art.textContent==='Starttest🔵');
    ok(source.innerHTML==='<article id="primary" title="A &amp; B">Start<b>test</b>🔵</article>');
    source.innerHTML=null;ok(!source.content.hasChildNodes());pass();
""",
"template-direct-children":"""
    const a=document.createElement('template'),child=document.createElement('span');
    a.appendChild(child);ok(a.contains(child)&&!a.content.contains(child)&&a.innerHTML==='');
    throws('HierarchyRequestError',()=>a.content.appendChild(a));
    ok(a.firstChild===child&&child.ownerDocument===document);pass();
""",
"import-attribute":"""
    const doc=document.implementation.createHTMLDocument('fresh');
    doc.body.setAttributeNS('urn:test','ns:mode','idle');
    const raw=doc.body.getAttributeNode('ns:mode'),copy=document.importNode(raw,true);
    ok(copy!==raw&&copy.value==='idle'&&copy.ownerDocument===document&&copy.ownerElement===null);
    ok(raw.ownerElement===doc.body&&raw.ownerDocument===doc);pass();
""",
"import-document-type":"""
    const doc=document.implementation.createHTMLDocument('fresh'),d=doc.implementation.createDocumentType('html','public','urn:version');
    const imported=document.importNode(d);
    ok(doc.doctype instanceof DocumentType&&doc.doctype.parentNode===doc&&doc.doctype.name==='html');
    ok(imported.parentNode===null&&imported.publicId==='public'&&imported.systemId==='urn:version');
    ok(imported.ownerDocument===document&&d.ownerDocument===doc);
    throws('NotSupportedError',()=>document.importNode(doc,true));pass();
""",
"deferred-custom-element":"""
    const calls=[];
    customElements.define('clip-shell',class extends HTMLElement{
      constructor(){super();calls.push('created')}
      connectedCallback(){calls.push('connected')}
    });
    source.innerHTML='<clip-shell><p>ready</p></clip-shell>';
    ok(calls.length===0);
    const copy=document.importNode(source.content,true);
    ok(calls.join()==='created');
    host.append(copy);
    ok(calls.join()==='created,connected');pass();
""",
"detached-document":"""
    const sub=document.implementation.createHTMLDocument('test');
    sub.body.innerHTML='<template><section>alpha</section><template><span>nested</span></template></template>';
    const tpl=sub.body.querySelector('template');
    const ready=document.importNode(tpl,true);
    ok(ready.ownerDocument===document&&ready.content.ownerDocument!==tpl.content.ownerDocument);
    ok(ready.content.querySelector('template').content.ownerDocument===ready.content.ownerDocument);
    ok(ready.content.querySelector('section').textContent==='alpha');pass();
""",
"transactional-limit":"""
    host.innerHTML='<span>kept</span>';
    throws('RangeError',()=>host.innerHTML='x'.repeat(33000));
    ok(host.innerHTML==='<span>kept</span>');
    throws('RangeError',()=>host.innerHTML='<span title="'+'a'.repeat(1800)+'"></span>');
    ok(host.firstChild.textContent==='kept');pass();
""",
}
prefix="""<!doctype html><html><head><title>pending</title></head><body>
<template id="source"><article id="panel"><p>A &amp; B</p></article><template><span id="inside">Inside</span></template></template>
<template id="mixed">one<b>two</b>three</template>
<template><meta http-equiv="Content-Security-Policy" content="script-src 'none'"><base href="unused/">
<script>globalThis.inertExecution=1</script><script src="inert.js"></script></template>
<section id="target"></section>
<script>
const source=document.getElementById('source'),host=document.getElementById('target');
const panelNode=source.content.firstElementChild;
function pass(){if(document.title!=='failed')document.title='pass'}
function fail(){document.title='failed';throw Error('template assertion')}
function ok(v){if(!v)fail()}
function throws(name,f){try{f()}catch(e){ok(e.name===name);return}fail()}
"""
start=time.monotonic()
with TemporaryDirectory(dir="tmp") as td:
    page=Path(td)/"panel.html"
    (Path(td)/'inert.js').write_text('globalThis.inertExecution=2;',encoding='utf-8')
    failed=[]
    for key,source in cases.items():
        page.write_text(prefix+source+"</script></body></html>",encoding="utf-8")
        r=run(["./build/lilt","--dump","--enable-local-scripts",str(page)],text=True,capture_output=True,timeout=5)
        if r.returncode or 'title="pass"' not in r.stdout or 'scripts=1 ' not in r.stdout or 'errors=0 ' not in r.stdout:
            failed.append(key)
            print("FAIL",key,r.returncode,r.stdout[:260],r.stderr[:120])
    if failed:
        raise SystemExit(f"{len(failed)} errors: "+", ".join(failed))
print(f"{len(cases)} local template checks: {time.monotonic()-start:.3f}s")
