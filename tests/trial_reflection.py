#!/usr/bin/python3
"""One acquisition per local document, separate fresh worker per grant set.
The numbers are fixed authored markers, not page content or URLs.
"""
from pathlib import Path
from html.parser import HTMLParser
import json,sys
from trial_suffix import Case,Local,run,require,sri,POLICY,CLASSIC

# Both prelude and reader observe a live collection, not a snapshot. The
# candidate and final script must not exist in the first parser checkpoint.
BEFORE=b'''(()=>{
  window.prefixOK = document.scripts.length===1 &&
    document.currentScript===document.scripts[0] &&
    document.currentScript.id==='before' && !document.querySelector('#chosen') &&
    !document.getElementById('after') && !document.scripts.namedItem('chosen');
  window.listBefore = document.scripts;
  window.unexpected = 0;
  document.addEventListener('error',e=>{
    if(e.target&&e.target.id==='chosen') window.unexpected++;
  },true);
})();'''
SOURCE=b'''if(document.currentScript && document.currentScript.id==='chosen' &&
  document.currentScript===document.scripts.namedItem('chosen') &&
  document.currentScript.parentNode.id==='tray'){
  window.installs=(window.installs||0)+1;
}else{window.unexpected++}'''
THROW=SOURCE+b'''
window.authorMarker = 7;
var ordinaryVar = 8;
function ordinaryFunction(){ return 9; }
let ordinaryLexical = 10;
throw new Error('deliberate fixture error');'''
# Caller requests both cases in a file-only Chrome reference too.
STATE=b'''(()=>{
   const present=window.installs===1;
   const intact=window.authorMarker===7 && window.ordinaryVar===8 &&
     ordinaryVar===8 && typeof window.ordinaryFunction==='function' &&
     window.ordinaryFunction===ordinaryFunction && ordinaryFunction()===9 &&
     typeof ordinaryLexical==='number' && ordinaryLexical===10 &&
     !('ordinaryLexical' in window);
   const absent=!('authorMarker' in window) && !('ordinaryVar' in window) &&
     !('ordinaryFunction' in window) && !('ordinaryLexical' in window) &&
     typeof ordinaryLexical==='undefined' && typeof ordinaryVar==='undefined' &&
     typeof ordinaryFunction==='undefined' && typeof window.installs==='undefined';
   window.carryOK = present ? intact : absent;
})();'''
READER=STATE+b'''(()=>{
  const c=document.getElementById('chosen'), me=document.currentScript;
  const list=document.scripts, original=__SLOT__;
  let verdict='';
  if(!window.prefixOK) verdict='prefix';
  else if(!c) verdict='missing';
  else if(!me || me.id!=='after' || !c.parentNode || c.parentNode.id!=='tray' ||
    !(c instanceof HTMLScriptElement)) verdict='owner';
  else if(list!==window.listBefore || list.namedItem('chosen')!==c ||
    list[1]!==c || list.item(1)!==c || list.length!==3 ||
    list[2]!==me || document.querySelector('#tray > #chosen')!==c) verdict='order';
  else if(c.previousSibling!==list[0] || c.nextSibling!==me ||
    list[0].nextSibling!==c || me.previousSibling!==c) verdict='sibling';
  else if(Object.keys(original).some(k=>c.getAttribute(k)!==original[k]) ||
    c.className!=='chip' || c.hasAttribute('nonce') ||
    c.getAttribute('id')!=='chosen' ||
    (c.hasAttribute('src') && c.src!==new URL(c.getAttribute('src'),location.href).href) ||
    c.defer!==c.hasAttribute('defer') || c.async!==c.hasAttribute('async') ||
    c.noModule!==c.hasAttribute('nomodule') ||
    (c.hasAttribute('type') && c.getAttribute('type')!==c.type) ||
    (c.hasAttribute('integrity') && c.getAttribute('integrity')!==c.integrity)) verdict='attrs';
  else if(c.text || c.textContent) verdict='content';
  else if(c.defer && typeof window.installs!=='undefined') verdict='order';
  else if(c.getAttribute('src')==='/throw' && !window.carryOK) verdict='effect';
  if(c) c.addEventListener('error',()=>{window.unexpected++});
  document.addEventListener('DOMContentLoaded',()=>{
    if(document.currentScript!==null) verdict='drain';
    if(c && c.getAttribute('src')==='/mutate'){
      c.addEventListener('load',()=>{window.unexpected++});
      c.remove();c.src='/replacement';document.getElementById('tray').appendChild(c);
      if(list.length!==3 || list.item(2)!==c) verdict='requeue';
    }
  });
  window.addEventListener('load',()=>{
    if(document.currentScript!==null) verdict='drain';
    if(window.unexpected) verdict='emission';
    if(typeof window.installs!=='undefined' && window.installs!==1) verdict='effect';
    document.title=verdict || (window.installs===1?'ran':'inert');
  });
})();'''

# Independent observer: compare each supported DOM value against what the
# original fixture declared, not merely against another getter on the node.
class Expected(HTMLParser):
    slot=None
    def handle_starttag(self,tag,attrs):
        table=dict(attrs)
        if tag=='script' and table.get('id')=='chosen':
            require(self.slot is None,'ambiguous fixture')
            keys=['id','class','src','type','async','defer','nomodule','integrity',
                  'referrerpolicy','fetchpriority','charset','crossorigin']
            self.slot={k:(table[k] or '') if k in table else None for k in keys}

def consumer(html):
    expected=Expected()
    expected.feed(html.decode());expected.close()
    require(expected.slot is not None,'missing fixture')
    return READER.replace(b'__SLOT__',json.dumps(expected.slot).encode())

class Fixture(Local):
    def do_GET(self):
        if self.path.startswith('/page/'):return super().do_GET()
        s=self.server;s.seen.append(self.path)
        if s.is_peer or any(h in self.headers for h in ('Authorization','Cookie','Proxy-Authorization')):
            s.unexpected=True
        known={'/pre':BEFORE,'/throw':THROW,
               '/grant':SOURCE,'/mutate':SOURCE,'/invalid':SOURCE,'/a.js':SOURCE}
        if self.path.startswith('/last/'):
            index=int(self.path[6:])
            known[self.path]=consumer(s.cases[index].html)
        if self.path not in known:s.unexpected=True
        body=known.get(self.path,b'')
        self.send_response(200 if body else 404)
        self.send_header('Content-Type','text/html' if self.path=='/invalid' else CLASSIC)
        self.send_header('X-Content-Type-Options','nosniff')
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Length',str(len(body)))
        self.end_headers();self.wfile.write(body)

def pages(other):
    rows=[]
    def add(label,src='/grant',attrs='',*,admit=True,fetch=True,inline='',errors=0):
        tag=('<script id="chosen" class="chip"'+((' src="'+src+'"') if src else '')+
             attrs+'>'+inline+'</script>')
        final='/last/'+str(len(rows))
        html=('<!doctype html><html><head><title>untouched</title></head><body>'+
              '<div id="tray"><script id="before" src="/pre"></script>'+tag+
              '<script id="after" src="'+final+'"></script></div></body></html>').encode()
        log=('/pre',)+(('/grant' if src.startswith('../') else src,) if fetch else ())+(final,)
        count=2+int(admit)
        rows.append(Case(label,html,POLICY,log,(count,2,0,1,count,errors,2 if admit else 1)))
    add('extensionless')
    add('ordinary js','/a.js')
    add('metadata',attrs=' type="text/javascript" nonce="private" referrerpolicy="no-referrer"')
    add('same-origin relative','../grant')
    add('matching integrity',attrs=' integrity="'+sri('sha384',SOURCE)+'"')
    add('async',attrs=' async')
    add('defer',attrs=' defer')
    add('attribute mutation and reinsertion','/mutate')
    add('throw preserves scope','/throw',errors=1)
    add('MIME blocked','/invalid',admit=False)
    add('SRI blocked',attrs=' integrity="'+sri('sha384',BEFORE)+'"',admit=False)
    add('nomodule blocked',attrs=' nomodule',admit=False,fetch=False)
    add('cross-origin blocked',other+'/grant',admit=False,fetch=False)
    add('no classic script class',attrs=' type="text/plain"',admit=False,fetch=False)
    add('crossorigin unsupported',attrs=' crossorigin="anonymous"',admit=False,fetch=False)
    add('charset and priority',attrs=' charset="utf-8" fetchpriority="high"')
    add('inline denied','',admit=False,fetch=False,inline='window.unexpected++')
    return rows

def record(item,nums):
    n,a,ae,am,b,be,bm=nums
    return dict(label=item.label,acquired=n,restricted=dict(programs=a,errors=ae,marker=am),
        ordinary=dict(programs=b,errors=be,marker=bm),asset_requests=len(item.log))
def main():
    require(len(sys.argv)==1,'no external arguments')
    report={name:run('trial-reflection',name,handler=Fixture,pages=pages,record=record)
            for name in ('lilt-js-trial','lilt-js-v8-trial')}
    require(len({json.dumps(v['cases']) for v in report.values()})==1,'engine comparison')
    Path('tmp/reflection-report.json').write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
