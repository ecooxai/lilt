"""Fixed synthetic samples only. No caller-selectable source or address."""
from dataclasses import dataclass
import hashlib,struct
from pathlib import Path

ROOT=Path('build/isolated/pair')
POLICY=b"default-src 'none'; script-src 'self'; object-src 'none'; base-uri 'none'"
BASE='https://lilt.invalid'
U=lambda *a:struct.pack('<'+'I'*len(a),*a)
CASE=0x4c504331
PHASES={'s':1,'d':2,'a':3}
BEFORE=b"""window.opened=document.currentScript===document.scripts[0] &&
 document.scripts.length===1 && document.currentScript.id==='s1';
window.collection=document.scripts;
document.addEventListener('DOMContentLoaded',()=>{
 if(opened && window.completeSlots && document.currentScript===null)
   document.title=window.readOK?'read':'unread';
});"""
END=b"""(()=>{
 const list=document.scripts;
 let ok=list===collection && list.length===COUNT && document.currentScript===list[COUNT-1];
 for(let i=0;i<list.length;i++) {
   const n=list[i];
   if(!n||n.parentNode.id!=='tray'||n.id!=='s'+(i+1)||list.namedItem(n.id)!==n||
      (i&&n.previousSibling!==list[i-1])||n.text!=='')ok=false;
 }
 window.completeSlots=ok;
})();"""
PROVIDE=b"window.pairProvider=function PairProvider(){};"
READ=b"(()=>{const key=['pair','Provider'].join('');const v=window[key];if(v.prototype)window.readOK=true;})();"
BAD=b"throw new Error('controlled unrelated fault');"
CODE={'p':PROVIDE,'x':b'window.differentData=7;','r':READ,
      'f':BAD,'b':b'if(window.pairProvider)'+BAD,'t':PROVIDE+BAD,
      'n':b'window.alreadyReady=true;','q':b'window.readOK=true;',
      'm':b'window.unrelatedMissing.prototype;',
      'w':b'if(!window.pairProvider)'+BAD}
# Original one-based DOM ordinals include the leading visibility observer.
# Expectations are chosen before any guest starts. Neither dispatch order
# nor whether a read is repaired selects the consumer in advance.
@dataclass(frozen=True)
class Case:
    name:str
    sequence:str
    target:int
    expected:str
    phases:str=''
    alternate:bool=False
    negative:str=''
    def order(self):
        return tuple([1]+[PHASES[v] for v in (self.phases or 's'*len(self.sequence))]+[1])
    def path(self,i):
        return ('/library.bin' if self.alternate else '/provider') if i==self.target else f'/s{i}.js'
    def source(self,i):
        if i==1:return BEFORE
        if i==len(self.order()):return END.replace(b'COUNT',str(i).encode())
        return CODE[self.sequence[i-2]]

CASES=(
    Case('provider earlier','pr',2,'consistent'),
    Case('non-js suffix','pr',2,'consistent',alternate=True),
    Case('not the provider','xr',2,'unrepaired'),
    Case('provider later','rp',3,'late'),
    Case('deferred provider','pr',2,'late','ds'),
    Case('deferred consumer','rp',3,'consistent','ds'),
    Case('ordered deferred','pr',2,'consistent','dd'),
    Case('async candidate','pr',2,'inconclusive','as'),
    Case('async consumer','pr',2,'inconclusive','sa'),
    Case('no attributable consumer','pq',2,'inconclusive'),
    Case('earlier common fault both','fpr',3,'inconclusive'),
    Case('earlier common fault B','pbr',2,'inconclusive'),
    Case('earlier common fault A','pwr',2,'inconclusive'),
    Case('provider writes then throws','tr',2,'inconclusive'),
    Case('first consumer wins despite later success','rpr',3,'late'),
    Case('later unrelated failure not a repair','xrf',2,'unrepaired'),
    Case('still fails on different receiver','pmr',2,'unrepaired'),
    Case('visible consumer success plus later error','prf',2,'consistent'),
)
# These additionally signed controls have ordinary fixture-only bodies.
# An invalid intake is rejected in the guest, or when comparing the two
# individually valid PREPARED messages, before a GO is made available.
REFUSALS=tuple(Case(label,'pr',2,'discard',negative=label) for label in (
    'changed common','changed HTML','extra response','candidate wrong MIME',
    'other policy','source count','candidate not granted','unexpected A grant',
    'different effective URL','wrong ordinal','duplicate source','redirect',
    'wrong candidate kind','changed phase'))
CORPUS=CASES+REFUSALS

def make(case_id,role):
    c=CORPUS[case_id-1];order=c.order();n=len(order)
    fault=c.negative if role==2 or c.negative=='unexpected A grant' else ''
    if fault=='changed phase':order=order[:1]+(2,)+order[2:]
    html='<!doctype html><html><head><title>initial</title></head><body><div id="tray">'
    if fault=='changed HTML':html=html.replace('<body>','<body class="other">')
    urls=[]
    for i,phase in enumerate(order,1):
        flags={1:'',2:' defer',3:' async'}[phase]
        path=c.path(i)
        if i==c.target and fault=='wrong candidate kind':path='/provider.js'
        urls.append((BASE+path).encode())
        html+=f'<script id="s{i}" src="{path}"{flags}></script>'
    html=(html+'</div></body></html>').encode()
    policy=POLICY if fault!='other policy' else b"default-src 'none'; script-src 'none'"
    prefix=U(CASE,role,case_id,n+int(fault=='source count'),c.target,len(policy),len(html),0)+policy+html
    raw=bytearray(prefix)
    normalized=bytearray(prefix[8:])
    for i,(phase,url) in enumerate(zip(order,urls),1):
        source=c.source(i);mime=b'text/javascript';status=200
        if fault=='changed common' and i==1:source+=b'\n'
        if fault=='duplicate source' and i==3:url=urls[0]
        blank=U(i,phase,0,0,0,0)
        if i==c.target:
            normalized.extend(blank)
            if (role==1 and fault!='unexpected A grant') or fault=='candidate not granted':
                raw.extend(blank);continue
            if fault=='candidate wrong MIME':mime=b'text/html'
            if fault=='different effective URL':url+=b'.changed'
            if fault=='redirect':status=302
        idx=i+int(i==2 and fault=='wrong ordinal')
        record=U(idx,phase,status,len(url),len(mime),len(source))+url+mime+source
        raw.extend(record)
        if i!=c.target:normalized.extend(record)
    if fault=='extra response':raw.extend(record)
    return bytes(raw),hashlib.sha256(normalized).digest()

def corpus_hash():
    h=hashlib.sha256()
    for i in range(1,len(CORPUS)+1):
        for role in (1,2):
            blob,_=make(i,role)
            h.update(U(len(blob)));h.update(blob)
    return h.hexdigest()

if __name__=='__main__':print(corpus_hash())
