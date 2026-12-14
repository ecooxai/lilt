"""Lilt's own document.script lifecycle probes; no remote page or WPT claim."""
from pathlib import Path
import subprocess, tempfile, time
START='<!doctype html><html><head><title>initial</title></head><body><p id=anchor>before</p>'
END='</body></html>'
def one(source,attrs=''):
    return '<script '+attrs+'>'+source+'</script>'
def check(source,attrs=''):
    return one("const d=document,c=d.currentScript,l=d.scripts;function eq(v){if(!v)throw Error('failed')}"+source+";d.title='PASS'",attrs)
cases={
  'identity':(1, check("""eq(c===d.getElementById('unit')&&c===unit&&c===l[0]);
    eq(c instanceof HTMLScriptElement&&c.ownerDocument===d&&c.parentNode===d.body);
    eq(c.previousElementSibling===anchor&&c.isConnected&&c.className==='capture');
    eq(c.getAttribute('type')==='text/javascript'&&c.type==='text/javascript'&&!c.async&&!c.defer);
    eq(c.src===''&&c.crossOrigin===null&&!c.noModule&&c.text===c.textContent&&c.text.includes('unit'));""",
    'id=unit type="text/javascript" class=capture')),
  'collection':(1,check("""eq(l===d.scripts&&l instanceof HTMLCollection&&l.length===1);
    eq(l.item(0)===c&&l.item(1)===null&&l[1]===undefined&&l.namedItem('a')===c);
    eq(d.getElementsByTagName('script')[0]===c&&d.querySelector('script')===c);
    c.remove();eq(!c.isConnected&&c===d.currentScript&&l.length===0&&l.namedItem('a')===null&&l[0]===undefined);
    d.body.appendChild(c);eq(c.isConnected&&l[0]===c&&l.length===1);""",'id=a')),
  'ordering':(2, one("window.first=document.currentScript","id=a")+check("""
    eq(c===l[1]&&l.length===2&&first===l[0]&&first.nextElementSibling===c);
    d.body.insertBefore(c,first);eq(c===l[0]&&l[1]===first);
    first.id='moved';eq(l.namedItem('a')===null&&l.namedItem('moved')===first);""",'id=b')),
  'dynamic':(1,check("""const x=d.createElement('script');eq(x.async);x.async=false;x.defer=true;
    eq(!x.async&&x.defer&&x.hasAttribute('defer'));x.type='text/plain';x.text='not code';
    eq(x.textContent==='not code');x.setAttribute('name','temp');d.body.appendChild(x);
    eq(l.length===2&&l.item(1)===x&&l.namedItem('temp')===x);
    x.remove();eq(l.length===1&&l[1]===undefined);""")),
  'nomodule':(2, one("window.wrong=true","nomodule id=legacy")+one(
       "window.good=document.scripts[1].noModule&&document.getElementById('legacy').noModule&&!window.wrong","type=module nomodule")+
       one("if(good&&document.currentScript===null)document.title='PASS'","type=module")),
  'direct text':(1, check("""const x=d.createElement('script'), span=d.createElement('span');
      span.textContent='nested';x.text='a';x.appendChild(span);x.appendChild(d.createTextNode('b'));eq(x.text==='ab');
      x.text=null;eq(x.text==='null'&&x.textContent==='null');""")),
  'microtask':(1,one("""const source=document.currentScript;
    Promise.resolve().then(()=>{if(source===document.scripts[0]&&document.currentScript===source)document.title='PASS'});""")),
  'parser boundary':(2,one("""if(document.scripts.length===1&&!document.getElementById('upcoming')&&
       typeof window.upcoming==='undefined')window.ready=true;""")+check("""eq(window.ready&&l.length===2&&c===window.upcoming);""",'id=upcoming')),
  'enum':(1,check("""eq(c.crossOrigin==='anonymous'&&c.fetchPriority==='high'&&c.referrerPolicy==='origin');
       c.fetchPriority='unknown';eq(c.fetchPriority==='auto'&&c.getAttribute('fetchpriority')==='unknown');
       c.crossOrigin='USE-CREDENTIALS';eq(c.crossOrigin==='use-credentials');
       c.referrerPolicy='bad';eq(c.referrerPolicy==='');c.charset='utf-8';eq(c.getAttribute('charset')==='utf-8');""",
       'fetchpriority=HIGH referrerpolicy=Origin crossorigin=INVALID')),
  'supports':(1,check("""eq(HTMLScriptElement.supports('classic')&&HTMLScriptElement.supports('module'));
       eq(!HTMLScriptElement.supports('Module')&&!HTMLScriptElement.supports('importmap'));
       const x=d.createElement('script');eq(x.async);x.setAttribute('async','');x.removeAttribute('async');eq(!x.async);
       eq(x.fetchPriority==='auto'&&x.referrerPolicy===''&&x.crossOrigin===null);""")),
  'module':(2,one("window.sync=document.currentScript;")+one("""if(document.currentScript===null&&sync===document.scripts[0]&&
     document.scripts.item(1).type==='module')document.title='PASS';""",'type=module')),
  'load':(1,one("""if(document.currentScript)window.addEventListener('load',function(){
     if(document.currentScript===null)document.title='PASS';
  });""")),
  'generated':(1,one("""const parentScript=document.currentScript;
      const x=document.createElement('script');x.id='posted';window.log=[];
      x.text="log.push(document.currentScript.id);Promise.resolve().then(()=>log.push(document.currentScript.id))";
      document.body.appendChild(x);log.push(document.currentScript.id);
      x.remove();document.body.appendChild(x);
      Promise.resolve().then(()=>{if(document.currentScript===parentScript&&log.join('/')==='posted/owner/owner')document.title='PASS'});
      """,'id=owner')),
  'generated subtree':(1,check("""const box=d.createElement('div'),x=d.createElement('script');
       x.textContent="window.executions++";window.executions=0;box.appendChild(x);
       eq(!window.executions);d.body.appendChild(box);eq(window.executions===1);
       box.appendChild(x.cloneNode(true));eq(window.executions===1);""")),
  'disabled cases':(1,check("""window.count=0;
       for(const key of ['src','noModule','type']){
           const x=d.createElement('script');x[key]=key==='noModule'?true:key==='type'?'module':'unrequested.js';
           x.text='count++';d.body.appendChild(x)
       }
       eq(count===0);""")),
  'inert string markup':(1,check("""const x=d.createElement('div');window.denied=true;
       x.innerHTML='<script>window.denied=false<'+ '/script>';d.body.appendChild(x);
       eq(window.denied);""")),
  'program count cap':(1,check("""window.executions=0;let refused=0;
      for(let j=0;j<17;j++){
          const x=d.createElement('script');x.text='window.executions++';
          try{d.body.appendChild(x)}catch(e){if(e.name==='RangeError')refused++;else throw e}
      }
      eq(window.executions===16&&refused===1&&d.currentScript===c);""")),
  'nested depth cap':(1,check("""window.level=0;window.omitted=false;
      function next(){window.level++;if(window.level>=6)return;
         const x=d.createElement('script');x.text='next()';
         try{d.body.appendChild(x)}catch(e){if(e.name==='RangeError')window.omitted=true;else throw e}}
      next();eq(window.level===5&&window.omitted&&d.currentScript===c);""")),
  'nested':(1,check("""let called=0;const cb=()=>{eq(c===d.currentScript);called++};
    d.addEventListener('signal',cb);d.dispatchEvent(new Event('signal'));eq(called===1);""")),
  'readonly':(1,check("""eq(c.async&&c.defer);d.currentScript=window;eq(d.currentScript===c);
    c.type='application/javascript';eq(c.getAttribute('type')===c.type);
    c.crossOrigin='anonymous';eq(c.getAttribute('crossorigin')==='anonymous');
    c.crossOrigin=null;eq(c.getAttribute('crossorigin')===null);""",'async defer')),
  'disconnected clone':(1,check("""const x=c.cloneNode(true);eq(x instanceof HTMLScriptElement&&x!==c);
     eq(x.id===c.id&&x.textContent===c.textContent&&l.length===1);
     d.body.appendChild(x);eq(l.length===2&&l[1]===x&&d.currentScript===c);""",'id=cloned')),
  'wrapper identity':(1,check("""eq(Object.prototype.toString.call(l)==='[object HTMLCollection]');
     eq(c.constructor===HTMLScriptElement&&typeof HTMLScriptElement.prototype==='object');
     let count=0;try{l.item.call({},0)}catch(e){if(e.name==='TypeError')count++}
     try{new HTMLCollection()}catch(e){if(e.name==='TypeError')count++}eq(count===2);""")),
}
with tempfile.TemporaryDirectory(dir='tmp') as folder:
    doc=Path(folder)/'source.html'
    start=time.monotonic()
    for engine in ('quickjs','v8'):
        fail=[]
        for name,(count,source) in cases.items():
            doc.write_text(START+source+END)
            p=subprocess.run(['./build/lilt','--js-engine',engine,'--enable-local-scripts','--dump',str(doc)],
               text=True,capture_output=True,timeout=6)
            if p.returncode or 'title="PASS"' not in p.stdout or ('scripts=%s errors=0 '%count) not in p.stdout:
                fail.append((name,p.returncode,p.stdout[:108],p.stderr[:120]))
        # Even script-src allowing parser inline code is not a grant for
        # this limited file-only dynamically-created-script experiment.
        locked=START.replace('<head>',"""<head><meta http-equiv="Content-Security-Policy" content="script-src 'unsafe-inline'">""")
        doc.write_text(locked+one("""const x=document.createElement('script');document.title='locked';
            x.text='document.title="unexpected"';document.body.appendChild(x);""")+END)
        p=subprocess.run(['./build/lilt','--js-engine',engine,'--enable-local-scripts','--dump',str(doc)],
               text=True,capture_output=True,timeout=6)
        if p.returncode or 'title="locked"' not in p.stdout or 'scripts=1 errors=0 ' not in p.stdout:
            fail.append(('file-policy-deny',p.returncode,p.stdout[:108],p.stderr[:120]))
        if fail:
            print('FAILED',engine,[f[0] for f in fail]);raise RuntimeError(fail[0])
        print('PASS',len(cases)+1,engine,'parser-owned script DOM probes, %.3fs cumulative'%(time.monotonic()-start))
