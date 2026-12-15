"""Signed, independently authored offline example packets. Nothing on disk is a site transcript."""
from dataclasses import dataclass
from pathlib import Path
import hashlib,base64,struct
from corpus import U,CASE,BASE,BEFORE,PROVIDE,BAD
ROOT=Path('build/isolated/pair/check')
NONCE=b'yGlbzrcNtqdMikn3'
SALT=b"'nonce-"+NONCE+b"'"
ONE=b"default-src 'none'; script-src "+SALT+b" 'strict-dynamic'; object-src 'none'"
TWO=b"script-src 'self' "+SALT+b"; connect-src 'none'"
META=b"script-src 'self' "+SALT
STATE=b'{"kind":"seed"}'
LATCH=b"""window.checkpoint=document.scripts.length===4 && document.scripts[1].text==='{"kind":"seed"}';"""
FINAL=b"""(()=>{
 const s=document.scripts;
 let good=s===collection&&s.length===7&&document.currentScript===s[6]&&checkpoint;
 for(let i=0;i<7;i++) {
   const a=s[i];
   if(!a||a.id!=='s'+(i+1)||a.parentNode.id!=='tray'||s.namedItem(a.id)!==a||
     (i&&a.previousSibling!==s[i-1])||a.getAttribute('nonce')!==null)good=false;
 }
 window.completeSlots=good&&s[1].type==='application/json'&&s[4].text===''&&
   s[4].getAttribute('src')===ORIGINAL_SRC;
})();"""
INTRO=b'(()=>{const k=["pair","Provider"].join("");'
TAIL=b'if(v.prototype)window.readOK=true;})();'
READS={
  'indexed':b'const v=window[k];',
  'decoy':b'const v=globalThis[k];window["different"+"Key"];',
  'ordinary object':b'const v=({})[k];',
  'named':b'const v=window.pairProvider;',
  'present undefined':b'window[k]=undefined;const v=window[k];',
  'undefined literal':b'const v=void 0;',
  'accessor':b'const o={get [k](){return window[k]}};const v=o[k];',
  'caught first':b'try {window[k].prototype}catch{}const v=({})[k];',
  'direct rethrow':b'try {window[k].prototype}catch{}throw new TypeError("prototype undefined");const v=window[k];',
  'forged error':b'throw new TypeError("cannot read property of undefined: prototype");const v=window[k];',
}
# The original consumer is always slot 7. It is NOT necessarily the
# seventh attempted program: slot 2 is JSON, slot 5 may have no grant.
@dataclass(frozen=True)
class Case:
    name:str
    expected:str='inconclusive'
    read:str='indexed'
    candidate:int=1
    consumer:int=1
    provider:str='yes'
    mask:str=''
    alt:bool=False
    refusal:int=0
    target:int=5
    @property
    def negative(self):return self.name if self.refusal else ''
    def order(self):return (1,4,1,1,self.candidate,1,self.consumer)

SUCCESSES=(
   Case('earlier dependency','consistent'),
   Case('alias with decoy lookup','consistent',read='decoy',alt=True),
   Case('deferred consumer','consistent',consumer=2),
   Case('both deferred','consistent',candidate=2,consumer=2),
   Case('unrelated payload','unrepaired',provider='no'),
   Case('late declaration','late',candidate=2),
   Case('async provider',candidate=3),
   Case('async consumer',consumer=3),
   Case('unrelated precursor',mask='before'),
   Case('newly masked early error',mask='added'),
   Case('earlier write then fault',provider='throw'),
)+tuple(Case(k,read=k) for k in READS if k not in ('indexed','decoy'))
# For the signed negative image A still has a valid packet. Only B
# receives the indicated refusal sample. Never replace a missing source
# with an approved one. Exit stage, no GO and zero output are mandatory.
DENIALS={
    11:['document MIME','document charset','duplicate document MIME','document transfer'],
    12:['base element','inert container'],
    13:['duplicate src','hidden tag','unknown attribute','handler attribute','partial script'],
    14:['malformed nonce','second layer','meta denial','strict host only',
        'duplicate policy','policy mismatch','inline overreach','unsupported sink'],
    15:['ordinary js','two contrasts','duplicate candidate','shifted target'],
    16:['cross origin','query','fragment','dot segment','encoded byte',
        'empty path segment','module source','credentials','nomodule','source type'],
    17:['different target','redirect','reused response','additional record','missing grant','bad phase'],
    18:['same MIME twice','duplicate charset','bad charset','MIME fallback','no MIME',
        'bad length','encoded','ambiguous size','refresh','extra parameter','duplicate length'],
    19:['stronger mismatch','candidate integrity','invalid utf8'],
}
CORPUS=SUCCESSES+tuple(Case(k,'discard',refusal=v) for v,names in DENIALS.items() for k in names)

def digest(b,alg='sha256'):
    return alg.encode()+b'-'+base64.b64encode(hashlib.new(alg,b).digest())
def headers(data,kind,bug,policies=()):
    fields=[(b'Content-Type',kind+b'; charset=UTF-8'),(b'Content-Length',str(len(data)).encode())]
    if bug in ('document MIME','MIME fallback'):fields[0]=(b'Content-Type',b'text/plain')
    if bug in ('document charset','bad charset'):fields[0]=(b'Content-Type',kind+b'; charset=utf-16')
    if bug in ('duplicate document MIME','same MIME twice'):fields.append((b'CONTENT-TYPE',kind))
    if bug=='duplicate charset':fields[0]=(b'Content-Type',fields[0][1]+b';charset=utf-8')
    if bug=='no MIME':fields.pop(0)
    if bug=='extra parameter':fields[0]=(b'Content-Type',kind+b'; quality=1')
    if bug=='bad length':fields[1]=(b'Content-Length',str(len(data)+1).encode())
    if bug=='duplicate length':fields.append(fields[1])
    if bug in ('document transfer','ambiguous size'):fields.append((b'Transfer-Encoding',b'chunked'))
    if bug=='encoded':fields.append((b'Content-Encoding',b'gzip'))
    if bug=='refresh':fields.append((b'Refresh',b'5'))
    fields.extend((b'Content-Security-Policy',p) for p in policies)
    return b''.join(k+b': '+v+b'\r\n' for k,v in fields)+b'\r\n'

def make(eid,role):
    case=CORPUS[eid-1]
    refusal=case.negative if role==2 else ''
    first,second,meta=ONE,TWO,META
    if refusal=='second layer':second=b"script-src 'none'"
    if refusal=='meta denial':meta=b"script-src 'none'"
    if refusal=='strict host only':first=b"script-src 'self' 'strict-dynamic'"
    if refusal=='duplicate policy':first+=b"; script-src 'self'"
    if refusal=='unsupported sink':first+=b"; require-trusted-types-for 'script'"
    if refusal=='inline overreach':second=b"script-src 'self'"
    if refusal=='policy mismatch':first=first.replace(NONCE,b'notTheSameNonce')
    prefix=b'<!doctype html><html><head><title>initial</title><meta http-equiv="Content-Security-Policy" content="'+meta+b'">'
    if refusal=='base element':prefix+=b'<base href="/">'
    html=prefix+b'</head><body><div id="tray">'
    if refusal=='inert container':html+=b'<template>'
    entries=[]
    source=BASE.encode()+b'/pkg/a.live' if case.alt else b'/assets/bundle'
    source={'ordinary js':b'/assets/foo.js','cross origin':b'https://example.invalid/assets/b',
       'query':b'/pkg/v?x','fragment':b'/pkg/v#1','dot segment':b'/pkg/../v',
       'encoded byte':b'/pkg/%41','empty path segment':b'/pkg//v'}.get(refusal,source)
    for i,phase in enumerate(case.order(),1):
        initial=b'<script id="s'+str(i).encode()+b'"'
        if i==2:
            html+=initial+b' type="application/json">'+STATE+b'</script>'
            entries.append(None);continue
        nonce=b'_' + b'!' if refusal=='malformed nonce' and i==5 else NONCE
        initial+=b' nonce="'+nonce+b'"'
        if i in (1,4):
            html+=initial+b'>'+(BEFORE if i==1 else LATCH)+b'</script>'
            entries.append(None);continue
        location=source if i==5 else b'/lib/p'+str(i).encode()+b'.js'
        if refusal=='two contrasts' and i==3:location=b'/assets/another'
        if refusal=='duplicate candidate' and i==6:location=b'/lib/p3.js'
        url=location if location.startswith(b'https://') else BASE.encode()+location
        tag=initial+b' src="'+location+b'"'+{1:b'',2:b' defer',3:b' async'}[phase]
        body=b'void 0;'
        if i==3:
            if case.mask=='before':body=BAD
            sri=digest(body)+b' '+digest(body if refusal!='stronger mismatch' else b'other','sha384')
            tag+=b' integrity="'+sri+b'"'
        if i==5:
            body={'yes':PROVIDE,'no':b'window.somethingElse=1;','throw':PROVIDE+BAD}[case.provider]
            tag+={'duplicate src':b' src="/other/path"','unknown attribute':b' extra="test"',
                'handler attribute':b' onload="void 0"','module source':b' type="module"',
                'credentials':b' crossorigin="use-credentials"','nomodule':b' nomodule',
                'source type':b' type="text/plain"','candidate integrity':b' integrity="'+digest(b'other')+b'"'}.get(refusal,b'')
            if refusal=='invalid utf8':body+=bytes([255])
        if i==6 and case.mask=='added':body=b'if(window.pairProvider)'+BAD
        if i==7:body=FINAL.replace(b'ORIGINAL_SRC',b"'"+source+b"'")+INTRO+READS[case.read]+TAIL
        if i==5 and refusal=='hidden tag':html+=b'<!-- fixture gap -->'
        html+=tag+b'>'+ (b' ' if i==5 and refusal=='partial script' else b'') +b'</script>'
        entries.append((url,body))
    if refusal=='inert container':html+=b'</template>'
    html+=b'</div></body></html>'
    meta=headers(html,b'text/html',refusal if 'document' in refusal else '',(first,second))
    target=6 if refusal=='shifted target' else case.target
    prefix=U(CASE,role,eid,len(entries),target,len(meta),len(html),0)+meta+html
    packet=bytearray(prefix);common=bytearray(prefix[8:])
    for i,(phase,entry) in enumerate(zip(case.order(),entries),1):
        empty=U(i,phase,0,0,0,0)
        record=empty
        if entry and not (i==target and (role==1 or refusal=='missing grant')):
            url,body=entry
            bug=refusal if i==target and 'document' not in refusal else ''
            if bug=='different target':url+=b'/other'
            if bug=='bad phase':phase=2
            status=302 if bug=='redirect' else 200
            kind=b'application/javascript' if case.alt else b'text/javascript'
            raw=headers(body,kind,bug)
            record=U(i,phase,status,len(url),len(raw),len(body))+url+raw+body
            if bug=='reused response':record=prev
        packet.extend(record);common.extend(empty if i==target else record)
        if entry:prev=record
    if refusal=='additional record':packet.extend(record)
    return bytes(packet),hashlib.sha256(common).digest()

def corpus_hash():
    h=hashlib.sha256()
    for i in range(1,len(CORPUS)+1):
        for role in (1,2):
            raw,_=make(i,role);h.update(U(len(raw)));h.update(raw)
    return h.hexdigest()
if __name__=='__main__':print(len(CORPUS),corpus_hash())
