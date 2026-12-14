#!/usr/bin/python3
"""Native script bridge integration on scratch local files. No remote or physical input."""
from tempfile import TemporaryDirectory
from pathlib import Path
from subprocess import run
import time,re
cases=[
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
