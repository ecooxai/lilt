"""Finite, invented offline transcript. No URL argument, broker or server."""
from dataclasses import dataclass
from pathlib import Path
import hashlib,base64,struct

BOX=Path('build/isolated/typed')
NONCE='Qmx1ZQ=='
CODE="script-src 'nonce-Qmx1ZQ==' 'strict-dynamic' https:; base-uri 'self'"
REQUIRE="require-trusted-types-for 'script'"
PERMIT='trusted-types note'
FIXED=(CODE,REQUIRE,PERMIT)
MAGIC=0x54544f31
PACK=4194304
TARGET=b'https://lilt.invalid/unit.js'
FIRST=b"""var trail='S', typed=null, linked=false;
function check(ok){if(!ok)throw Error('control')}
check(document.currentScript.id==='start');"""
STATE=b'{"label":"After"}'
UNIT=b"""check(trail==='S' && document.currentScript.id==='unit');
var parserNode=document.currentScript, denied=0;
check(parserNode.getAttribute('src')==='/unit.js' && parserNode.src==='https://lilt.invalid/unit.js');
try{parserNode.setAttribute('src','/unit.js')}catch(e){if(e instanceof TypeError)denied++}
try{parserNode.src='/other.js'}catch(e){if(e instanceof TypeError)denied++}
check(denied===2 && parserNode.getAttribute('src')==='/unit.js');
var value=JSON.parse(document.getElementById('seed').textContent).label;
check(value==='After');trail+='U';
try{
  var factory=trustedTypes.createPolicy('note',{createHTML:x=>'<span>'+x+'</span>'});
  typed=factory.createHTML(value);
  check(trustedTypes.isHTML(typed));linked=true;
}catch(e){check(e instanceof TypeError)}"""
LAST=b"""check(trail==='SU' && document.currentScript.id==='finish');
check(document.scripts.length===4 && document.scripts[2].id==='unit');
const v=document.getElementById('view');
let rejected=false;
try{v.innerHTML='<span>After</span>'}catch(e){check(e instanceof TypeError);rejected=true}
check(rejected && v.textContent==='Before');
if(linked){v.innerHTML=typed;check(v.firstChild.localName==='span' && v.textContent==='After')}
else check(typed===null && v.textContent==='Before');
document.title='Verified';document.getElementById('marker').textContent='Finished';"""

@dataclass(frozen=True)
class Trial:
    name:str
    stop:int=0
    after:int=0
    fields:tuple=FIXED
    modify:str=''

CASES=(
    Trial('three fields',after=1),
    Trial('layer order',after=1,fields=(PERMIT,CODE,REQUIRE)),
    Trial('independent prohibition',fields=(PERMIT+'; '+REQUIRE,CODE,'trusted-types other')),
    Trial('name withheld',fields=(CODE,REQUIRE,"trusted-types 'none'")),
    Trial('additional nonce accepted',after=1,fields=(CODE,REQUIRE+"; default-src 'nonce-Qmx1ZQ=='",PERMIT)),
    Trial('unknown directive',4,fields=(CODE,REQUIRE,PERMIT+'; unknown value')),
    Trial('nonce mismatch on later layer',4,fields=(CODE,REQUIRE+"; script-src 'nonce-Tm8='",PERMIT)),
    Trial('external nonce mismatch',4,modify='nonce'),
    Trial('missing enforced field',3,modify='report'),
    Trial('duplicate content type',3,modify='duplicate'),
    Trial('unverified length',3,modify='length'),
    Trial('ambiguous MIME',3,modify='mime'),
    Trial('response status',3,modify='redirect'),
    Trial('wrong target',3,modify='target'),
    Trial('wrong ordinal',5,modify='ordinal'),
    Trial('out of order span',5,modify='span'),
    Trial('program limit plus one',6,modify='extent'),
    Trial('integrity rejection',8,modify='integrity'),
    Trial('tampered author signature',1,modify='signature'),
    Trial('tampered header bytes',1,modify='header'),
    Trial('tampered asset',7,modify='asset'),
)
def metadata(i):
    case=CASES[i];m=case.modify
    def sri(name,body):
        return name+'-'+base64.b64encode(hashlib.new(name,body).digest()).decode()
    integrity=sri('sha256',UNIT)+' '+sri('sha512',b'not supplied' if m=='integrity' else UNIT)
    nonce='Tm8=' if m=='nonce' else NONCE
    unit=('<script id="unit" src="/unit.js" nonce="'+nonce+'" integrity="'+integrity+'">').encode()
    start=b'<script id="start" nonce="Qmx1ZQ==">'
    seed=b'<script id="seed" type="application/json">'
    end=b'<script id="finish" nonce="Qmx1ZQ==">'
    html=(b'<!doctype html><html><head><title>Initial</title></head><body>'
          b'<div id="view">Before</div><div id="marker">Waiting</div>')
    spans=b''
    for k,(tag,body,role) in enumerate(((start,FIRST,0),(seed,STATE,1),(unit,b'',2),(end,LAST,0))):
        if k==1:html+=b'<section>'
        if k==3:html+=b'</section>'
        begin=len(html);html+=tag;raw=len(html);html+=body
        slot=1 if m=='ordinal' and k==2 else k+1
        spans+=struct.pack('<5I',slot,begin,raw+(m=='span' and k==3),len(html),role)
        html+=b'</script>'
    html+=b'</body></html>'
    extent=len(FIRST)+len(STATE)+len(LAST)+4
    declared=PACK+1-extent if m=='extent' else len(UNIT)
    head='Content-Type: text/html; charset=UTF-8\r\nContent-Length: %d\r\n'%len(html)
    for n,field in enumerate(case.fields):
        key='Content-Security-Policy-Report-Only' if m=='report' and n==1 else 'Content-Security-Policy'
        head+=key+': '+field+'\r\n'
    head=(head+'\r\n').encode()
    asset='Content-Type: text/javascript; charset=UTF-8\r\n'
    if m=='duplicate':asset+=asset
    if m=='mime':asset=asset.replace('text/javascript','text/html')
    if m!='length':asset+='Content-Length: %d\r\n'%declared
    asset=(asset+'\r\n').encode()
    url=b'https://lilt.invalid/other.js' if m=='target' else TARGET
    envelope=struct.pack('<10I',MAGIC,i,len(head),len(html),len(asset),len(url),200,
                         302 if m=='redirect' else 200,declared,4)
    return envelope+spans+hashlib.sha256(UNIT).digest()+head+html+asset+url,extent+declared

def digest():
    h=hashlib.sha256(UNIT)
    for i in range(len(CASES)):
        buf,_=metadata(i)
        h.update(struct.pack('<I',len(buf)))
        h.update(buf)
    return h.hexdigest()

if __name__=='__main__':print(digest())
