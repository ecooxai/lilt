"""Assemble a single immutable v5 page and its ordered proof of handoff.

No URL, file input or transport here. Discovery returns only candidate
offsets. The producer must have obtained and bounded each input independently.
This procedure verifies association and byte-for-byte continuity, *not* TLS.
"""
import struct
from time import monotonic
from dataclasses import dataclass
from box import require,iso,invocation
from manifest import ORIGIN,WATCH,SCAN,plan,validate,split,sha
from bundle import MAX,ASSET,final

DOC=2*1024*1024
PROFILE=0x35544c42
SEAL=628
GRANT=76
LIMIT=7

@dataclass(frozen=True)
class RequestSet:
    document:bytes
    grants:tuple
    seen:int
    denied:int
    scanner:str
    clean:str
    due:float

def discover(doc,due):
    require(type(doc)==bytes and 40<len(doc)<=16+DOC and 0<due-monotonic()<=22,'document envelope')
    require(struct.unpack_from('=I',doc,4)[0]==2 and
            struct.unpack_from('=I',doc,24)[0]==len(WATCH) and doc[40:40+len(WATCH)]==WATCH,'fixed location')
    html,policy=split(doc)
    require(html and policy and b'\0' not in html and b'\0' not in policy,'source bytes')
    html.decode('utf-8');policy.decode('utf-8')
    scanner=iso.executable_id(SCAN)
    clean=iso.executable_id(SCAN.parent/'clean')
    grants,summary=plan(doc,invocation(SCAN),scanner)
    require(not summary['overflow'] and not summary['broker_declines'] and
            1<=len(grants)<=LIMIT and summary['selected']==len(grants),'unbounded plan')
    seen,denied=summary['external_seen'],summary['access_denied']
    require(seen==len(grants)+denied and seen<=96,'source conservation')
    req=RequestSet(doc,grants,seen,denied,scanner,clean,due)
    guard(req)
    return req

def guard(req):
    require(0<req.due-monotonic()<=22 and iso.executable_id(SCAN)==req.scanner and
            iso.executable_id(SCAN.parent/'clean')==req.clean,'scope expired')

def authorize(req,index,remaining):
    guard(req)
    require(0<=index<len(req.grants) and 0<remaining<=MAX,'delivery scope')
    item=req.grants[index]
    require(item.ordinal==index and validate(req.document,item)==item.path,'script reference')
    return item

def approve(req,i,entry,left):
    item=authorize(req,i,left)
    require(type(entry)==bytes and 24<len(entry)<=min(ASSET,left),'asset size')
    rc,hops,ul,ml,cl,bl=struct.unpack_from('=6I',entry)
    require(rc==200 and not hops and 0<ul<=512 and 0<ml<=128 and cl<=16384 and
            0<bl and 24+ul+ml+cl+bl==len(entry),'asset response')
    require(entry[24:24+ul]==ORIGIN+item.path and
            entry[24+ul:24+ul+ml] in (b'text/javascript',b'application/javascript'),'asset authority')
    require(b'\0' not in entry[24:],'resource byte sequence')
    entry[24+ul+ml:24+ul+ml+cl].decode('utf-8')
    entry[24+ul+ml+cl:].decode('utf-8')
    return struct.pack('=3I32s32s',i,item.start,item.end,item.tag,sha(entry))

def bind(req,entries):
    require(type(entries)==tuple and len(entries)==len(req.grants) and
            1<=len(entries)<=LIMIT and req.seen==len(entries)+req.denied,'missing or excess bodies')
    table=bytearray()
    left=MAX-(len(req.document)-16)
    for i,entry in enumerate(entries):
        table+=approve(req,i,entry,left)
        left-=len(entry)
    packet=bytes(final(req.document,entries))
    require(len(packet)==MAX+16-left,'incomplete assembly')
    header=struct.pack('=6I32s32s',PROFILE,1,SEAL,len(entries),req.seen,req.denied,
                       sha(req.document),sha(packet))
    proof=header+bytes(table)+bytes((LIMIT-len(entries))*GRANT)+struct.pack("=2I",int(req.due*1000000)&0xffffffff,int(req.due*1000000)>>32)
    require(len(proof)==SEAL,'handoff ABI')
    guard(req)
    return packet+proof
