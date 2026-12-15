"""Finite synthetic HTML and response bytes. No address or input option."""
import base64,hashlib,struct
from dataclasses import dataclass
from pathlib import Path

OUT=Path('build/isolated/pair/nominate')
ROOT=b'https://lilt.invalid'
MiB=1024*1024
U=lambda *v:struct.pack('<'+'I'*len(v),*v)
digest=lambda v:hashlib.sha256(v).hexdigest()
NONCE=b'xK31CujaJ43mfEt8'
TERM=b"'nonce-"+NONCE+b"'"
POL1=b"default-src 'none'; script-src "+TERM+b" 'strict-dynamic'; object-src 'none'"
POL2=b"script-src 'self' "+TERM+b"; connect-src 'none'"
META=b"script-src 'self' "+TERM
# Reasons are fixed, not estimated from observed worker results.
CASES={
  'mixed':0, 'long document':0, 'later omitted':0, 'slot maximum':0, 'node maximum':0,
  'state maximum':0, 'program maximum':0, 'document maximum':0,
  'expired':1,'double html type':2,'document over':2,'extra policy':2,
  'unsafe base':3,'inert template':3,'late policy':3,'broken close':3,
  'duplicate src':4,'ambiguous nonce':4,'wrong authored parent':4,'duplicate policy field':4,
  'unmodeled type':5,'credentialed':5,'handler':5,'inline restricted':5,'two policies differ':5,
  'meta differs':5,'repeated directive':5,'strict missing nonce':5,'two omissions':6,
  'no omission':6,'missing URL':6,'path suffix trap':6,'query':6,'duplicate target':6,'off origin':6,
  'slot over':7,'node over':7,'state over':7,'state total over':7,'eighth response':7,
  'swapped':8,'wrong binding':8,'changed target':8,'redirect':8,'missing asset':8,'extra asset':8,
  'double type':9,'wrong type':9,'ambiguous charset':9,'compressed':9,'length':9,
  'integrity':10,'bad UTF8':10,'program over':7,'declared mismatch':8,'stale receipt':12,
}
@dataclass
class Example:
    document:bytes
    spans:bytes
    assets:bytes
    rows:tuple
    candidate:int
    state_count:int
    nodes:int
    arm_a:int
    arm_b:int
    extents:tuple

def headers(kind,length,extra=b''):
    return b'Content-Type: '+kind+b'; charset=UTF-8\r\nContent-Length: '+str(length).encode()+b'\r\n'+extra+b'\r\n'

def generate(name):
    if name not in CASES:raise ValueError()
    big=name=='long document'
    count={'slot maximum':96,'slot over':97}.get(name,49 if big else 16)
    target=12 if name=='later omitted' else 4
    external=[2,4,6,8,10,12,14]
    if name=='eighth response':external.append(16)
    states={3:41,9:57}
    if name in ('state maximum','state over','state total over'):
        states={3:262144+int(name=='state over'),9:262144}
        if name=='state total over':states[11]=16
    if big:states={3:230187,9:192484}
    two={'repeated directive':POL2+b'; script-src '+TERM,
         'two policies differ':b"script-src 'nonce-ekf19s1d'",
         'strict missing nonce':b"script-src 'self' 'strict-dynamic'",
         'inline restricted':b"script-src 'self'"}.get(name,POL2)
    meta=b"script-src 'nonce-lQm5ft0'" if name=='meta differs' else META
    prefix=b'<!doctype html><html><head>'
    mt=b'<meta http-equiv="Content-Security-Policy" content="'+meta+b'">'
    if name=='duplicate policy field':mt=mt[:-1]+b' content="'+meta+b'">'
    if name=='unsafe base':prefix+=b'<base href="/lesson">'
    if name=='late policy':prefix+=b'<script nonce="'+NONCE+b'">void 0</script>'
    if name=='inert template':prefix+=b'<template><span></span></template>'
    # The oracle is emitted at construction time, before the C tokenizer runs.
    # Parent keys 2 and 3 represent head/body. Every other parent is its byte offset.
    doc=bytearray(prefix+mt)
    rows=[];records=[]
    total=0;target_bytes=0;projected=3
    widths=[1279,191,73,3901,1801,403,2054] if not big else [31721,214438,1174409,511145,67435,273495,241256]
    program_end=name in ('program maximum','program over')
    if program_end:widths[1]=4*MiB+int(name=='program over')-sum(widths[:1]+widths[2:])-sum(states.values())-7*13-16
    for i in range(1,count+1):
        if i==5:
            doc+=b'</head><body>'
            if big:
                doc+=b'<i></i>'*194;projected+=194
            if name in ('node maximum','node over'):
                extra=256-6+int(name=='node over')
                doc+=b'<i></i>'*extra;projected+=extra
            outer=len(doc);doc+=b'<main>'
            owner=len(doc);doc+=b'<article>';projected+=2
        if i==8:doc+=b'</article>';owner=outer
        if i==11:owner=len(doc);doc+=b'<section>';projected+=1
        if i==14:doc+=b'</section></main>';owner=3
        slot=i
        pid=2 if i<5 else owner
        if name=='wrong authored parent' and i==6:pid=3
        at=len(doc);phase=0;role=0
        tag=b'<script id="k'+str(i).encode()+b'"'
        if i in states:
            kind=b'application/json' if i==3 else b'application/ld+json'
            tag+=b' type="'+kind+b'"'
            code=b'{"key":"'+b'q'*(states[i]-10)+b'"}'
            phase=3;role=1
        else:
            tag+=b' nonce="'+NONCE+b'"'
            if i not in external:
                length=13 if not big else 23000+(i*977%3827)
                code=b'/*'+b'f'*(length-4)+b'*/'
            else:
                n=external.index(i)
                code=b'';role=3 if i==target else 2
                suffix=b'' if i==target or (i==6 and name=='two omissions') else b'.js'
                path=b'/static/unit-'+str(i).encode()+suffix
                if i==target:
                    path={'no omission':b'/unit.js','missing URL':b'','path suffix trap':b'/static/../unit',
                          'query':b'/unit?part=2','off origin':b'https://other.invalid/item'}.get(name,path)
                    tag+= {'unmodeled type':b' type="module"','handler':b' onload="return"',
                           'credentialed':b' crossorigin="use-credentials"',
                           'ambiguous nonce':b' nonce="ignored"'}.get(name,b'')
                if name=='duplicate target' and n==6:path=b'/static/unit-2.js'
                url=path if path.startswith(b'https:') else ROOT+path
                actual=path if n%2 else url
                tag+=b' src="'+actual+b'"'
                if i==target and name=='duplicate src':tag+=b' src="/second.js"'
                if i==8:phase=1;tag+=b' async'
                if i==12:phase=2;tag+=b' defer'
                width=widths[n] if n<len(widths) else 13
                body=b'/*'+bytes([65+n])*(width-4)+b'*/'
                if i==target:
                    target_bytes=width+1
                    sri=base64.b64encode(hashlib.sha384(body).digest())
                    tag+=b' integrity="sha384-'+sri+b'"'
                    if name=='integrity':body=b'Z'+body[1:]
                recname=name if i==target else ''
                if recname=='bad UTF8':body=b'\xff'+body[1:]
                kind=b'text/html' if recname=='wrong type' else b'application/javascript'
                extra={'double type':b'Content-Type: application/javascript\r\n',
                       'compressed':b'Content-Encoding: gzip\r\n'}.get(recname,b'')
                fields=headers(kind,len(body)+int(recname=='length'),extra)
                if recname=='ambiguous charset':fields=fields.replace(b'UTF-8',b'UTF-8; charset=UTF-8')
                if recname=='changed target':url+=b'x'
                record=U(slot+int(recname=='wrong binding'),phase,302 if recname=='redirect' else 200,
                         len(url),len(fields),len(body))+url+fields+body
                records.append(record);total+=len(body)
        doc+=tag+b'>';after=len(doc);doc+=code;stop=len(doc)
        doc+=b'</script>';total+=len(code)+1
        rows.append(U(i,at,after,stop,pid,phase,role))
    if name=='broken close':doc=doc[:-9]
    doc+=b'</body></html>'
    extra=b'Content-Security-Policy: '+POL1+b'\r\nContent-Security-Policy: '+two+b'\r\n'
    if name=='extra policy':extra+=b'Content-Security-Policy: '+POL2+b'\r\n'
    if name=='double html type':extra+=b'Content-Type: text/html\r\n'
    if name in ('document maximum','document over'):
        n=2*MiB+int(name=='document over')-8-len(headers(b'text/html',2*MiB,extra))-len(doc)
        doc+=b'<!--'+b'f'*(n-7)+b'-->'
    fields=headers(b'text/html',len(doc),extra)
    if name=='swapped':records[0],records[1]=records[1],records[0]
    if name=='missing asset':records.pop()
    if name=='extra asset':records.append(records[-1])
    if not target_bytes:raise ValueError('missing designated contrast')
    if name=='declared mismatch':widths[1]+=1
    return Example(U(len(fields),len(doc))+fields+doc,b''.join(rows),b''.join(records),tuple(rows),
                   target,len(states),projected,total-target_bytes,total,tuple(widths))

def ordered():
    """Reuse the existing long document, its authored slots and records."""
    sample=generate('long document')
    n,h=struct.unpack_from('<II',sample.document)
    raw=sample.document[8:8+n];html=sample.document[8+n:]
    if not raw.endswith(b'\r\n\r\n') or len(html)!=h:raise RuntimeError('unexpected document envelope')
    raw=raw[:-2]+b"Content-Security-Policy: require-trusted-types-for 'script'; trusted-types note\r\n\r\n"
    sample.document=U(len(raw),h)+raw+html
    return sample
