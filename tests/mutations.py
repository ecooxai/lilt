#!/usr/bin/python3
"""Project DOM mutation checks. Disposable local tabs, no network or hardware."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
import time

tests={
    "callback-and-batching": """
        let m=new MutationObserver(function(r,w){
          ok(this===m&&w===m&&r.length===2&&r[0] instanceof MutationRecord);
          ok(r[0].oldValue===null&&r[1].oldValue==='A'&&r[0].target===box&&r[1].attributeName==='class');
          pass();
        });
        m.observe(box,{attributeOldValue:true});
        box.className='A';box.className='B';
    """,
    "scope-propagation": """
        let m=new MutationObserver(fail);m.observe(document,{subtree:true,childList:true,attributes:true,attributeFilter:['data-x']});
        let item=document.createElement('p');box.append(item);item.className='skip';item.setAttribute('DATA-X','one');
        let a=m.takeRecords();ok(a.length===2&&a[0].addedNodes[0]===item&&a[1].attributeName==='data-x');
        ok(a[0].addedNodes.item(1)===null&&a[0].addedNodes instanceof NodeList&&[...a[0].addedNodes][0]===item);pass();
    """,
    "attributes-namespace": """
        let m=new MutationObserver(fail);m.observe(box,{attributes:true,attributeOldValue:true});
        box.setAttributeNS('urn:demo','x:mark','one');box.setAttributeNS('urn:demo','q:mark','two');
        box.removeAttributeNS('urn:demo','mark');let a=m.takeRecords();
        ok(a.length===3&&a.every(x=>x.attributeName==='mark'&&x.attributeNamespace==='urn:demo'));
        ok(a[2].oldValue==='two'&&a[1].oldValue==='one');pass();
    """,
    "keep-observer-between-batches": """
        let order=[],m=new MutationObserver(r=>{
          order.push(r[0].attributeName);
          if(r[0].attributeName==='id')box.className='again';
          else{ok(order.join()==='id,promise,class');pass();}
        });
        m.observe(box,{attributes:true});box.id='changed';Promise.resolve().then(()=>order.push('promise'));
    """,
    "disconnect": """
        let m=new MutationObserver(fail);m.observe(box,{childList:true});box.append('one');
        m.disconnect();box.replaceChildren();ok(!m.takeRecords().length);pass();
    """,
    "overlap": """
        let m=new MutationObserver(fail);m.observe(document,{subtree:true,attributes:true});
        m.observe(box,{attributeOldValue:true});box.id='element';let a=m.takeRecords();
        ok(a.length===1&&a[0].oldValue==='box');pass();
    """,
    "compound-child": """
        let m=new MutationObserver(fail);m.observe(box,{childList:true});let n=document.createElement('strong');
        box.append('hello ',n,' world');let a=m.takeRecords();ok(a.length===1&&a[0].addedNodes.length===3);
        n.textContent='new';ok(box.textContent==='hello new world'&&box.childNodes.length===3);
        box.replaceChildren('bye');let b=m.takeRecords();ok(b.length===1&&b[0].removedNodes.length===3&&
           b[0].removedNodes[1]===n&&b[0].addedNodes[0]===box.firstChild);pass();
    """,
    "fragment": """
        let f=document.createDocumentFragment();f.append('alpha','beta');
        let m=new MutationObserver(fail);m.observe(box,{childList:true});m.observe(f,{childList:true});
        box.append(f);let a=m.takeRecords();ok(a.length===2&&a[0].target===f&&a[1].target===box);
        ok(a[0].removedNodes[1]===box.lastChild&&a[1].addedNodes.length===2&&f.firstChild===null);pass();
    """,
    "preserve-removed-until-notify": """
        let sub=document.createElement('div');box.append(sub);
        let m=new MutationObserver(r=>{ok(r.length===1&&r[0].target===sub);});
        m.observe(box,{subtree:true,attributes:true});sub.remove();sub.id='before';
        Promise.resolve().then(()=>{sub.id='after';ok(!m.takeRecords().length);pass()});
    """,
    "transient-disconnect-reobserve": """
        let sub=document.createElement('div');box.append(sub);let m=new MutationObserver(fail);
        m.observe(box,{subtree:true,childList:true});sub.remove();ok(m.takeRecords().length===1);
        sub.append('before');ok(m.takeRecords().length===1);
        m.observe(box,{subtree:true,childList:true});sub.append('after');ok(!m.takeRecords().length);pass();
    """,
    "reinsert": """
        let a=document.createElement('i'),b=document.createElement('b'),c=document.createElement('u');
        box.append(a,b,c);let m=new MutationObserver(fail);m.observe(box,{childList:true});
        box.insertBefore(b,a);let r=m.takeRecords();
        ok(r.length===2&&r[0].previousSibling===a&&r[0].nextSibling===c&&r[1].nextSibling===a);
        ok(box.firstChild===b&&box.lastChild===c&&b.nextSibling===a);pass();
    """,
    "old-text-and-identity": """
        let m=new MutationObserver(fail);let old=word.firstChild;
        ok(old.nodeType===3&&old.data==='tea'&&old.parentNode===word);
        m.observe(word,{childList:true,subtree:true,characterDataOldValue:true});word.textContent='milk';
        let next=word.firstChild;next.appendData(' tea');let a=m.takeRecords();
        ok(a.length===2&&a[0].removedNodes[0]===old&&a[0].addedNodes[0]===next&&old.parentNode===null);
        ok(a[1].oldValue==='milk'&&a[1].target===next&&word.textContent==='milk tea');pass();
    """,
    "character-data-code-units": """
        let n=document.createTextNode('a😀b');let m=new MutationObserver(fail);m.observe(n,{characterDataOldValue:true});
        ok(n.length===4&&n.substringData(1,2)==='😀');n.replaceData(1,2,'z');n.insertData(1,'h');n.deleteData(0,1);
        let r=m.takeRecords();ok(r.length===3&&r[0].oldValue==='a😀b'&&r[1].oldValue==='azb'&&n.data==='hzb');pass();
    """,
    "normalize": """
        let n=word.firstChild;word.append('s','poon');let m=new MutationObserver(fail);
        m.observe(word,{childList:true,subtree:true,characterDataOldValue:true});
        word.normalize();let r=m.takeRecords();
        ok(r.length===3&&r[0].oldValue==='tea'&&r[1].previousSibling===n&&r[2].nextSibling===null&&word.textContent==='teaspoon');
        ok(word.childNodes.length===1&&n===word.lastChild);pass();
    """,
    "order": """
        let s=[],first=new MutationObserver(r=>s.push('first')),last=new MutationObserver(r=>s.push('last'));
        last.observe(word,{attributes:true});first.observe(box,{attributes:true});
        box.id='x';word.id='y';queueMicrotask(()=>{ok(s.join()==='first,last');pass()});
    """,
    "enumerated-reflection": """
        let input=document.getElementById('query'),b=document.getElementById('apply');
        let m=new MutationObserver(fail);m.observe(input,{attributeOldValue:true});
        input.type='Unlisted';ok(input.type==='text'&&input.getAttribute('type')==='Unlisted');
        input.type='SeArCh';ok(input.type==='search');input.placeholder='Type';
        let a=m.takeRecords();ok(a.length===3&&a[0].oldValue==='text'&&a[1].oldValue==='Unlisted'&&a[2].attributeName==='placeholder');
        b.type='RESET';ok(b.type==='reset'&&b.getAttribute('type')==='RESET');pass();
    """,
    "inner-text-and-filter": """
        let m=new MutationObserver(fail);m.observe(box,{attributeFilter:['title','lang'],attributeOldValue:true});
        box.title='hello';box.lang='en';box.className='skip';let r=m.takeRecords();
        ok(r.length===2&&box.getAttribute('lang')==='en'&&r[0].attributeName==='title');
        box.innerText='blue';ok(box.firstChild.data==='blue');pass();
    """,
    "ancestor-before-target-registration": """
        let calls=[];
        new MutationObserver(()=>calls.push("root")).observe(document,{subtree:true,attributes:true});
        new MutationObserver(()=>calls.push("target")).observe(box,{attributes:true});
        box.className="mark";queueMicrotask(()=>{ok(calls.join()==="target,root");pass()});
    """,
    "custom-attribute-filter": """
        let requests=0,m=new MutationObserver(fail);
        let f={get [Symbol.iterator](){requests++;return function*(){yield "title";yield "data-id"}}};
        m.observe(box,{attributeFilter:f});box.title='a';box.id='changed';
        ok(requests===1&&m.takeRecords().length===1);pass();
    """,
    "readonly": """
        let m=new MutationObserver(fail);m.observe(box,{childList:true});box.append('sample');
        let r=m.takeRecords()[0];r.type='other';r.addedNodes[0]=box;
        ok(r.type==='childList'&&r.addedNodes[0]===box.firstChild&&r.removedNodes.item(0)===null);
        ok(Object.prototype.toString.call(r)==='[object MutationRecord]');pass();
    """,
    "validation": """
        let m=new MutationObserver(fail),throws=0;
        for(let opts of [{},{childList:false},{attributeOldValue:true,attributes:false},{characterData:false,characterDataOldValue:true},
                             {attributeFilter:null},{attributeFilter:[],attributes:false}])
          try{m.observe(box,opts)}catch(e){if(e instanceof TypeError) throws++}
        ok(throws===6);m.observe(box,{attributeOldValue:false});box.id='x';ok(m.takeRecords()[0].oldValue===null);pass();
    """,
    "observer-isolation": """
        let log=[];
        window.addEventListener('error',e=>{e.preventDefault();log.push('error')});
        let a=new MutationObserver(()=>{throw Error('expected')}),b=new MutationObserver(()=>{ok(log.join()==='error');pass()});
        a.observe(box,{attributes:true});b.observe(box,{attributes:true});box.className='x';
    """,
}
prefix="""<!doctype html><html><head><title>pending</title></head><body>
<div id=box></div><span id=word>tea</span><input id=query type=text><button type=button id=apply></button><script>
function fail(){document.title='failed';throw new Error('mutation assertion')}
function ok(v){if(!v)fail()}function pass(){if(document.title!=='failed')document.title='pass'}
"""
start=time.monotonic()
with TemporaryDirectory(dir="tmp") as td:
    page=Path(td)/"mutation.html"
    failed=[]
    for key,source in tests.items():
        page.write_text(prefix+source+"</script></body></html>", encoding="utf-8")
        r=run(["./build/lilt","--dump","--enable-local-scripts",str(page)],text=True,capture_output=True,timeout=5)
        if r.returncode or 'title="pass"' not in r.stdout or 'scripts=1 ' not in r.stdout or 'errors=0 ' not in r.stdout:
            failed.append(key)
            print("FAIL",key,r.returncode,r.stdout[:320],r.stderr[:120])
    if failed:
        raise SystemExit(f"{len(failed)} errors: "+", ".join(failed))
print(f"{len(tests)} local mutation checks: {time.monotonic()-start:.3f}s")
