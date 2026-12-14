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
  'microtask':(1,one("""const source=document.currentScript;
    Promise.resolve().then(()=>{if(source===document.scripts[0]&&document.currentScript===null)document.title='PASS'});""")),
  'module':(2,one("window.sync=document.currentScript;")+one("""if(document.currentScript===null&&sync===document.scripts[0]&&
     document.scripts.item(1).type==='module')document.title='PASS';""",'type=module')),
  'load':(1,one("""if(document.currentScript)window.addEventListener('load',function(){
     if(document.currentScript===null)document.title='PASS';
  });""")),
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
        if fail:
            print('FAILED',engine,[f[0] for f in fail]);raise RuntimeError(fail[0])
        print('PASS',len(cases),engine,'parser-owned script DOM probes, %.3fs cumulative'%(time.monotonic()-start))
