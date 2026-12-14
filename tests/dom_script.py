#!/usr/bin/python3
"""Native script bridge integration on scratch local files. No remote or physical input."""
from tempfile import TemporaryDirectory
from pathlib import Path
from subprocess import run
import time,re
cases=[
("fixture broker not installed",'<script>document.title=typeof window.fetch</script>',"undefined"),
("opaque local origin",'<script>document.title=window.origin</script>',"null"),
("no virtual access",'<script>navigator.mediaDevices.getUserMedia({audio:true,video:true}).catch(e=>document.title=e.name)</script>',"NotAllowedError"),
("no screen access",'<script>navigator.mediaDevices.getDisplayMedia({video:true}).catch(e=>document.title=e.name)</script>',"NotAllowedError"),
("no hidden sources",'<script>navigator.mediaDevices.enumerateDevices().then(d=>document.title=String(d.length))</script>',"0"),
("no constraints",'<script>navigator.mediaDevices.getUserMedia({}).catch(e=>document.title=e.name)</script>',"TypeError"),
("camera off",'<video id="cam"></video><script>cam.play().catch(e=>document.title=e.name)</script>',"NotSupportedError"),
("deferred snapshot",'<script>setTimeout(()=>document.title="late",1);document.title="now"</script>',"now"),
("timer safety",'<script>try{setTimeout("x",1)}catch(e){document.title=e.name}</script>',"TypeError"),
("timer argument bound",'<script>try{setTimeout(()=>{},1,1,2,3,4,5)}catch(e){document.title=e.name}</script>',"RangeError"),
("timer capacity",'<script>let ids=[];for(let i=0;i<32;i++)ids.push(setInterval(()=>{},5));try{setTimeout(()=>{},5)}catch(e){ids.forEach(clearTimeout);document.title=e.name+":"+typeof setInterval(()=>{},5)}</script>',"RangeError:number"),
("performance clock",'<script>document.title=typeof performance.now()+":"+String(performance.now()>=0)</script>',"number:true"),
("sibling classic","<script src='logic/init.js?rev=2'></script><script>document.title=token+':body'</script>","first:body"),
("deferred order","<script defer src='logic/end.js'></script><script>document.title='markup'</script><script defer src='logic/tail.js'></script>","markup:end:tail"),
("unsupported script types","<script>document.title='kept'</script><script type=module src='logic/end.js'></script><script async src='logic/end.js'></script>","kept"),
("non script sibling","<script>document.title='kept'</script><script src='logic/text.txt'></script>","kept"),
("form controls","<input id=q type=text value=river><input type=checkbox id=star checked><select id=k><option value=one>First</option><option value=two selected>Second</option></select><script>document.title=[q.value,star.checked,k.value].join(':')</script>","river:true:two"),
("clone document","<section><p id=one class=\"old\">Hello</p></section><script>let other=document.cloneNode(true),y=other.getElementById('one');y.className='two';document.title=[other instanceof Document,other.defaultView===null,other.body.ownerDocument===other,y.className,one.className,y.textContent].join(':')</script>","true:true:true:two:old:Hello"),
("secondary document","<aside id=x>content</aside><script>let d=new Document();d.appendChild(document.documentElement.cloneNode(true));let p=d.getElementById('x');document.title=[p!==x,p.ownerDocument===d,d.documentElement.parentNode===d,d.body.nodeName,p.isConnected].join(':')</script>","true:true:true:BODY:true"),
("HTML document","<main id=x>before</main><script>let d=document.implementation.createHTMLDocument('Label');d.body.appendChild(x.cloneNode(true));let p=d.querySelector('#x');document.title=[p!==x,d.title,d.head.nodeName,d.body.nodeName,d.defaultView===null].join(':')</script>","true:Label:HEAD:BODY:true"),
("fragment order","<div id=x></div><script>let f=document.createDocumentFragment();let a=document.createElement('b'),b=document.createElement('i');f.append(a,b);x.appendChild(f);document.title=[f instanceof DocumentFragment,f.children.length,x.children.length,x.firstElementChild===a,a.nextElementSibling===b].join(':')</script>","true:0:2:true:true"),
("detached event","<main id=x></main><script>let d=document.implementation.createHTMLDocument();let p=d.createElement('div');let log=[];window.addEventListener('test',()=>log.push('window'));d.addEventListener('test',()=>log.push('document'));d.body.append(p);p.addEventListener('test',e=>log.push(e.composedPath().length));p.dispatchEvent(new Event('test',{bubbles:true}));document.title=log.join(':')</script>","4:document"),
("other nodes","<script>let f=document.createDocumentFragment();let c=document.createComment('visible to script');let p=document.createProcessingInstruction('target','text');let a=[];for(let n of [f,c,p]){n.addEventListener('z',function(){a.push(this.nodeType)});n.dispatchEvent(new Event('z'))}document.title=[...a,p.target,p.data,c.data].join(':')</script>","11:8:7:target:text:visible to script"),
("clone without handlers","<button id=x>Go</button><script>let count=0;x.addEventListener('click',()=>count++);x.cloneNode(true).click();x.click();document.title=String(count)</script>","1"),
("clone cycle","<section id=parent><div id=leaf></div></section><script>try{let fragment=new DocumentFragment();fragment.append(parent);leaf.append(fragment)}catch(e){document.title=String(!!e)}</script>","true"),
("document owner","<script>document.title=[document instanceof Document,document.ownerDocument===null,document.documentElement.parentNode===document,document.documentElement.parentElement===null,document.body.ownerDocument===document].join(':')</script>","true:true:true:true:true"),
("selector scope","<main id=m><div><b>one</b></div><b id=last>two</b></main><script>document.title=[m.querySelector(':scope > b')===last,m.querySelector('main > div b').textContent,m.querySelectorAll('div, b, b').length,m.lastElementChild===last].join(':')</script>","true:one:3:true"),
("selector invalid","<main id=m></main><script>let log=[];for(let q of [':not(', 'p>', '', '[a=b', 'div,', ':has(:has(p))'])try{m.querySelector(q)}catch(e){log.push(e.name)}document.title=[log.length,log.every(n=>n==='SyntaxError')].join(':')</script>","6:true"),
("selector logic","<section><b></b><i></i><b id=dog class=\"a b\"></b></section><script>document.title=[dog.matches('section :is(b, i):not(i)'),dog.matches('i + b:last-child'),dog.closest('section:has(> i + :scope)').nodeName,document.querySelectorAll(':where(section) b:nth-of-type(even)').length,document.querySelectorAll('b ~ b').length,document.getElementsByClassName('a b').length].join(':')</script>","true:true:SECTION:1:1:1"),
("selector changes","<p title=\"\" id=z data-item=\"blue-gray ocean\" lang=en-GB></p><script>const old=z.matches('[data-item~=ocean][data-item^=BLUE i][data-item$=ean][lang|=en][title=\"\"]');z.setAttribute(\"title\",\"UK\");z.className=\"hello\";document.title=[old,z.matches('.hello[title*=uk i]'),z.matches('[title=\"\"]')].join(':')</script>","true:true:false"),
("selector detached","<p id=t></p><script>let a=document.createElement('section');a.className='inner';a.append(t);document.title=[a.querySelector('section > p')===t,document.getElementById('t')===null,t.closest('.inner')===a,t.isConnected].join(':')</script>","true:true:true:false"),
("selector reorder","<section id=j><p id=j1></p><p id=j2></p><p id=j3></p></section><script>j.append(j1);document.title=[...j.querySelectorAll('p')].map(e=>e.id).join(',')+':'+j.firstElementChild.id+':'+j.lastElementChild.id+':'+j1.previousElementSibling.id</script>","j2,j3,j1:j2:j1:j3"),
("selector escapes","<i id=\"a:b\"></i><script>document.title=[document.querySelector('#a\\\\:b').id,document.querySelector('#a\\\\3a b').id].join('/')</script>","a:b/a:b"),
("selector nth","<section><a></a><b></b><a></a><a></a><b></b></section><script>document.title=['section > :nth-child(2n+1)','section > :nth-last-child(-n + 2)','section a:nth-last-of-type(2)','section > :only-child'].map(q=>document.querySelectorAll(q).length).join(':')</script>","3:2:1:0"),
("selector form","<form id=f><input required disabled><fieldset><input required></fieldset></form><script>document.title=[f.matches(':invalid'),f.querySelectorAll(':required').length,f.querySelector('input:enabled').closest('fieldset').matches(':invalid')].join(':')</script>","true:2:true"),
("attributes lower","<script>let p=document.createElement('p');p.setAttribute('MyKey','some'); document.title=[p.getAttribute('MYKEY'),p.getAttributeNS(null,'mykey'),p.getAttributeNS('','MyKey')===null].join(':')</script>","some:some:true"),
("attribute namespaces","<script>let p=document.createElement('p');p.setAttributeNS('urn:a','kind','one');p.setAttributeNS('urn:b','kind','two');p.setAttribute('KIND','changed');let a=p.getAttributeNS('urn:a','kind'); p.removeAttribute('kind');document.title=[a,p.getAttribute('kind'),p.attributes.length].join(':')</script>","changed:two:1"),
("namespace prefix","<script>let p=document.createElement('p');p.setAttributeNS('urn:abc','svg:fill','blue');p.setAttributeNS('urn:abc','vec:fill','green');document.title=[p.getAttributeNS('urn:abc','fill'),p.getAttributeNames()[0],p.attributes[0].prefix,p.attributes[0].localName].join(':')</script>","green:vec:fill:vec:fill"),
("toggle","<script>let p=document.createElement('p');document.title=[p.hasAttributes(),p.toggleAttribute('hidden'),p.toggleAttribute('hidden',true),p.hasAttributes(),p.toggleAttribute('hidden',false),p.hasAttributes()].join(':')</script>","false:true:true:true:false:false"),
("missing and empty","<script>let p=document.createElement('p');let a=p.getAttribute('class')===null;p.className='';let b=p.hasAttribute('class');p.removeAttribute('class');document.title=[a,b,p.hasAttribute('class'),p.className===''].join(':')</script>","true:true:false:true"),
("namespace errors","<script>let p=document.createElement('p');try{p.setAttributeNS(null,'foo:bar','x')}catch(e){document.title=e.name+':'+e.code}</script>","NamespaceError:14"),
("reflect style","<script>let p=document.createElement('p');p.style.color='red';let has=p.hasAttribute('style');p.removeAttribute('style');document.title=[has,p.style.color==='',p.attributes.length].join(':')</script>","true:true:0"),
("reentrant attribute","<script>let p=document.createElement('p');p.className={toString(){p.id='hello';p.className='before';return 'after'}};document.title=[p.className,p.id,p.attributes.length].join(':')</script>","after:hello:2"),
("legacy events","<script>const e=document.createEvent(\"Event\");try{document.dispatchEvent(e)}catch(x){document.title=[x.name,x.code,x instanceof DOMException].join(':')}e.initEvent(\"x\",true,true);e.preventDefault();document.body.dispatchEvent(e);document.title+=':'+e.returnValue+':'+(e.srcElement===document.body)</script>","InvalidStateError:11:true:false:true"),
("legacy custom","<script>const e=document.createEvent('customEvent');e.initCustomEvent('abc',true,true,{n:42});document.title=e.type+':'+e.detail.n+':'+e.bubbles</script>","abc:42:true"),
("event redispatch","<script>const e=new Event(\"go\");document.addEventListener(\"go\",()=>{try{document.dispatchEvent(e)}catch(err){document.title=err.name}});document.dispatchEvent(e)</script>","InvalidStateError"),
("tokens iterator","<script>let l=document.body.classList;l.value=\" A B A  b \";document.title=[[...l].join(''),l.length,l[2],l.item(3),l.value.length,Object.prototype.toString.call(l)].join(':')</script>","ABb:3:b::10:[object DOMTokenList]"),
("tokens identity","<script>let l=document.body.classList;document.title=[l instanceof DOMTokenList,l.keys===Array.prototype.keys,l.values===Array.prototype.values,l[Symbol.iterator]===Array.prototype.values,l.entries===Array.prototype.entries,l.forEach===Array.prototype.forEach].join(',')</script>","true,true,true,true,true,true"),
("token errors","<script>let l=document.body.classList;let a=[];for(let n of [\"\",\"a b\"]){try{l.add('first',n)}catch(x){a.push(x.name)}}document.title=a.join(',')+':'+l.length</script>","SyntaxError,InvalidCharacterError:0"),
("token replace","<script>let l=document.body.classList;l.add(\"alpha\",\"beta\",\"gamma\",\"alpha\");document.title=l.replace(\"beta\",\"delta\")+\":\"+l+\":\"+l.toggle(\"gamma\",false)+\":\"+l</script>","true:alpha delta gamma:false:alpha delta"),
("event identity","<div id=\"outer\"><button id=\"target\">click</button></div><script>const e=new Event(\"open\",{bubbles:true,cancelable:true});document.title=[e.type,e.bubbles,e.cancelable,e.defaultPrevented,e.isTrusted,e.eventPhase,e.target===null,e.composedPath().length].join(\",\")</script>","open,true,true,false,false,0,true,0"),
("event phases","<div id=\"outer\"><button id=\"target\">click</button></div><script>const a=[];for(const n of [window,document,outer,target]){n.addEventListener('ping',e=>a.push(e.eventPhase),true);n.addEventListener('ping',e=>a.push(e.eventPhase))}target.dispatchEvent(new Event('ping',{bubbles:true}));document.title=a.join('')</script>","11122333"),
("event path","<div id=\"outer\"><button id=\"target\">click</button></div><script>const custom=new CustomEvent('go',{detail:{n:23},bubbles:true});outer.addEventListener('go',e=>{document.title=[e.detail.n,e.target===target,e.currentTarget===outer,e.composedPath()[0]===target,e.composedPath().at(-1)===window].join(',')});target.dispatchEvent(custom);document.title+=','+custom.composedPath().length</script>","23,true,true,true,true,0"),
("event duplicate","<div id=\"outer\"><button id=\"target\">click</button></div><script>let n=0;function f(){n++};const a=new EventTarget();a.addEventListener('x',f);a.addEventListener('x',f);a.dispatchEvent(new Event('x'));a.removeEventListener('x',f);a.dispatchEvent(new Event('x'));document.title=String(n)</script>","1"),
("event once","<div id=\"outer\"><button id=\"target\">click</button></div><script>let n=0;target.addEventListener('x',{handleEvent(){n++}},{once:true});for(let i=0;i<2;i++)target.dispatchEvent(new Event('x'));document.title=String(n)</script>","1"),
("event cancellation","<div id=\"outer\"><button id=\"target\">click</button></div><script>const e=new Event('x',{cancelable:true});target.addEventListener('x',e=>e.preventDefault());document.title=[target.dispatchEvent(e),e.defaultPrevented,e.returnValue].join(',')</script>","false,true,false"),
("event passive","<div id=\"outer\"><button id=\"target\">click</button></div><script>const e=new Event('x',{cancelable:true});target.addEventListener('x',e=>e.preventDefault(),{passive:true});document.title=String(target.dispatchEvent(e))</script>","true"),
("event propagation","<div id=\"outer\"><button id=\"target\">click</button></div><script>let n=0;target.addEventListener('x',e=>{n++;e.stopImmediatePropagation()});outer.addEventListener('x',()=>n++);target.addEventListener('x',()=>n++);target.dispatchEvent(new Event('x',{bubbles:true}));document.title=String(n)</script>","1"),
("event click","<div id=\"outer\"><button id=\"target\">click</button></div><script>let n=0;target.onclick=e=>{n++;target.click()};outer.addEventListener('click',e=>{document.title=n+':'+e.type+':'+(e instanceof MouseEvent)});target.click()</script>","1:click:true"),
("event queue","<div id=\"outer\"><button id=\"target\">click</button></div><script>const a=[];queueMicrotask(()=>a.push(1));Promise.resolve().then(()=>a.push(2));window.onload=()=>{a.push(3);document.title=a.join('')}</script>","123"),
("event fragment","<div id=\"outer\"><button id=\"target\">click</button></div><script>const d=document.createElement('span');let names=[];d.addEventListener('go',e=>names.push(e.composedPath().length));d.dispatchEvent(new Event('go'));document.body.appendChild(d);d.dispatchEvent(new Event('go'));document.title=names.join(',')</script>","1,5"),
("sheet media",'<style id="sheet" media="print">p{color:red}</style><script>const initial=sheet.media;sheet.media="screen";document.title=initial+" "+sheet.getAttribute("media")</script>',"print screen"),
("attributes",'<div id="x" data-topic="Lilt"></div><script>const original=x.getAttribute("data-topic");x.setAttribute("data-topic","Study");x.setAttribute("aria-label","Sample");x.removeAttribute("aria-label");document.title=original+" "+x.getAttribute("data-topic")+" "+x.hasAttribute("aria-label")</script>',"Lilt Study false"),
("initial geometry",'<div style="padding:4px;width:100px;height:60px;border:2px solid blue" id="x"></div><script>const box=x.getBoundingClientRect();document.title=[box.width,box.height,x.clientWidth,x.clientHeight,box.right-box.x].join("-")</script>',"112-72-108-68-112"),
("inline style",'<div id="x" style="color: red; width: 5px;"></div><script>const s=x.style;s.color="green";s.marginLeft="13px";document.title=s.getPropertyValue("color")+" "+s.width+" "+s.getPropertyValue("margin-left")</script>',"green 5px 13px"),
("priority",'<div id="x"></div><script>const s=x.style;s.setProperty("font-size","32px","important");document.title=s.fontSize+" "+s.getPropertyPriority("font-size")+" "+s.removeProperty("font-size")+" "+!s.fontSize</script>',"32px important 32px true"),
("clear",'<div id="x" style="color: pink; transform: translateX(44px)"></div><script>x.style.transform="";document.title=String(!x.style.transform)+" "+x.style.color</script>',"true pink"),
("custom casing",'<div id="x"></div><script>const s=x.style;s.setProperty("--Tone","green");s.setProperty("--tone","blue");document.title=s.getPropertyValue("--Tone")+" "+s.getPropertyValue("--tone")</script>',"green blue"),
("implicit document",'<title>initial</title><p id=p>A</p><script>document.body.className="page"; document.title=document.documentElement.tagName+" "+document.head.tagName+" "+p.parentNode.className</script>',"HTML HEAD page"),
("lifecycle",'<p id="x">old</p><script>let log=[];document.addEventListener("DOMContentLoaded",()=>log.push(document.readyState));window.addEventListener("load",()=>{log.push(document.readyState);document.title=log.join(",")})</script>',"interactive,complete"),
("classes",'<div id="intro" class="a b"></div><script>intro.classList.remove("a");intro.classList.add("green","bar");intro.classList.toggle("bar");document.title=intro.className+" "+document.querySelectorAll(".green").length</script>',"b green 1"),
("new tree",'<main id=m></main><script>const section=document.createElement("section");section.id="child";section.setAttribute("class","note");section.textContent="body";m.appendChild(section);document.title=document.getElementById("child").getAttribute("class")+" "+m.children.length+" "+m.firstChild.textContent</script>',"note 1 body"),
("remove",'<div id="z"><p id="para">sample</p></div><script>para.remove();document.title=String(z.firstElementChild===null)+" "+String(!document.getElementById("para"))</script>',"true true"),
("head style",'<div id="box">styled</div><script>let style=document.createElement("style");style.appendChild(document.createTextNode("#box{color:green}"));document.head.appendChild(style);document.title="sheet"</script>',"sheet"),
("text data",'<p id="x">hello</p><script>x.firstChild.data="after";x.id="new";document.title=document.querySelector("#new").textContent</script>',"after"),
("body load",'<p id="label">before</p><script>function go(){document.title=label.textContent}</script>',"before"),
("CDATA",'<script><![CDATA[document.title="CDATA";]]></script>',"CDATA"),
("DOM cycle refused",'<main id=h></main><script>h.appendChild(h)</script>',None),
("unsupported tag refused",'<script>document.body.appendChild(document.createElement("iframe"))</script>',None),
("rejected malformed setter",'<p id="s">안녕</p><script>s.textContent="a".repeat(30000);document.title="changed"</script>',None),
]
start=time.monotonic()
with TemporaryDirectory(dir="tmp") as tmp:
    scripts=Path(tmp)/"logic"
    scripts.mkdir()
    (scripts/"init.js").write_text("globalThis.token='first';")
    (scripts/"end.js").write_text("document.title+=':end';")
    (scripts/"tail.js").write_text("document.title+=':tail';")
    (scripts/"text.txt").write_text("document.title='not a script';")
    for i,(name,content,expected) in enumerate(cases):
        f=Path(tmp)/("case"+str(i)+".html")
        attrs=' onload="go()"' if name=="body load" else ''
        f.write_text(content if name=="implicit document" else '<html><head><title>initial</title></head><body'+attrs+'>'+content+'</body></html>')
        r=run(["./build/lilt","--dump","--enable-local-scripts","--screenshot",str(f.with_suffix(".png")),str(f)],
            capture_output=True,text=True,timeout=5)
        assert r.returncode==0,(name,r.returncode,r.stderr,r.stdout)
        if expected is None:
            assert 'title="initial"' in r.stdout and 'scripts=-1' in r.stdout,(name,r.stdout)
        else:
            assert f'title="{expected}"' in r.stdout and re.search(r'scripts=[1-9]',r.stdout),(name,r.stdout)
        if name=="head style":assert 'css_rules=1' in r.stdout
        print(name,"OK")
print(f"{len(cases)} script bridge checks: {time.monotonic()-start:.3f}s")
