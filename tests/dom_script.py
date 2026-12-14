#!/usr/bin/python3
"""Native script bridge integration on scratch local files. No remote or physical input."""
from tempfile import TemporaryDirectory
from pathlib import Path
from subprocess import run
import time,re
cases=[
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
