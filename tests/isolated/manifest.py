"""Validate scanner hints against exact immutable, credential-free source bytes.
No JavaScript or arbitrary URL leaves the sandbox as a request. A manifest is
valid only for its own response bytes, effective CSP, URL and offset set."""
from pathlib import Path
from dataclasses import dataclass
import hashlib,re,sys,struct
from box import require,iso,invocation,probe
from acquire import acquire
from synthetic import transcript

ROOT=Path("build/isolated")
SCAN=(ROOT/'lilt-scan').resolve()
ORIGIN=b'https://www.youtube.com'
WATCH=ORIGIN+b'/watch?v=aqz-KE-bpKQ'
SEARCH=ORIGIN+b'/results?search_query=Big+Buck+Bunny'
ATTR=re.compile(rb"""\s+([A-Za-z][A-Za-z0-9:_-]{0,62})(?:\s*=\s*(?:"([^"<>\r\n]*)"|'([^'<>\r\n]*)'|([A-Za-z0-9.+/_=-]+)))?""")
PATH=re.compile(rb'/[a-zA-Z0-9_+/.=~-]{1,416}\.js\Z')
sha=lambda body:hashlib.sha256(body).digest()

@dataclass(frozen=True)
class Asset:
    ordinal:int
    start:int
    end:int
    path:bytes
    document:bytes
    tag:bytes

def split(doc):
    raw=struct.unpack('=10I',doc[:40])
    tag,v,n,count,status,hops,ul,ml,cl,bl=raw
    require((tag,n,count,status,hops)==(0x4f424931,len(doc)-16,1,200,0) and v in (2,3))
    require(ul<128 and ml==9 and cl<=16384 and bl>0 and len(doc)==40+ul+ml+cl+bl)
    require(doc[40:40+ul] in (WATCH,SEARCH) and doc[40+ul:40+ul+ml]==b'text/html')
    return doc[-bl:],doc[40+ul+ml:40+ul+ml+cl]

def parse_tag(html,end):
    require(isinstance(end,int) and 9<=end<=len(html) and html[end-1]==62)
    start=html.rfind(b'<',max(0,end-4096),end)
    require(start>=0 and html[start:start+7].lower()==b'<script')
    src=html[start+7:end-1].rstrip()
    pos=0;attrs={}
    while pos<len(src):
        m=ATTR.match(src,pos)
        require(m is not None and len(attrs)<64,'ambiguous attribute grammar')
        key=m[1].lower();require(key not in attrs and not key.startswith(b'on'))
        attrs[key]=next((x for x in m.groups()[1:] if x is not None),b'')
        pos=m.end()
    require(b'src' in attrs and b'nonce' in attrs and b'nomodule' not in attrs)
    require(attrs.get(b'type',b'').lower() in (b'',b'application/javascript',b'text/javascript'))
    require(attrs.get(b'crossorigin',b'').lower() in (b'',b'anonymous'))
    path=attrs[b'src'].removeprefix(ORIGIN)
    require(PATH.fullmatch(path) is not None and all(x not in (b'',b'.',b'..') for x in path[1:].split(b'/')),'path refused')
    require(re.fullmatch(rb'[A-Za-z0-9+/_-]{1,128}={0,2}',attrs[b'nonce']) is not None)
    return start,path,attrs[b'nonce']

def validate(doc,asset):
    require(sha(doc)==asset.document,'changed document')
    html,policy=split(doc)
    start,path,nonce=parse_tag(html,asset.end)
    require(start==asset.start and path==asset.path and sha(html[start:asset.end])==asset.tag,'changed opening tag')
    require(b"'nonce-"+nonce+b"'" in policy,'unbound nonce')
    return path

OMISSIONS=('none','unavailable offset','nonce not authorized','credentials or CORS',
           'source list','metadata policy','not an absolute local path','query','fragment',
           'path grammar','authority','nomodule','not a classic script',
           'not .js','path length','path segment','character outside allowed path alphabet')

def plan(doc,cmd,digest):
    require(type(doc)==bytes)
    html,_=split(doc)
    fresh=bytearray(doc);struct.pack_into('=I',fresh,4,3)
    rc,n,count,overflow,denied,faults,phase,*offsets=probe(SCAN,cmd,digest,fresh)
    require(not rc and n==count+overflow+denied and not faults)
    require(phase<len(OMISSIONS) and bool(denied)==bool(phase))
    chosen=[];rejected=0
    for k,end in enumerate(offsets[:count]):
        try:
            start,path,_=parse_tag(html,end)
            asset=Asset(k,start,end,path,sha(doc),sha(html[start:end]))
            validate(doc,asset)
        except RuntimeError:
            rejected+=1
            continue
        chosen.append(asset)
    return tuple(chosen),dict(external_seen=n,access_denied=denied,overflow=overflow,
        broker_declines=rejected,selected=len(chosen),first_decline=OMISSIONS[phase])

SCRIPT=b'<script src="/files/build.one.js" nonce="Qmx1ZQ==" defer></script>'
POLICY="script-src 'self', require-trusted-types-for 'script', script-src 'strict-dynamic' 'nonce-Qmx1ZQ==' https:"
def example(script=SCRIPT,policy=POLICY):
    doc=transcript(script.decode(),policy=policy)
    raw=bytearray(doc[:40]+WATCH+doc[40+len(b'https://lilt.invalid/lesson'):])
    struct.pack_into('=II',raw,4,2,len(raw)-16)
    struct.pack_into('=I',raw,24,len(WATCH))
    return bytes(raw)

def check(cmd,digest):
    doc=example()
    assets,meta=plan(doc,cmd,digest)
    require(len(assets)==1 and validate(doc,assets[0])==b'/files/build.one.js',meta)
    for changed in (doc.replace(b'Initial',b'Altered'),doc.replace(b'one.js',b'two.js'),doc.replace(b"'self'",b"'none'")):
        try:validate(changed,assets[0])
        except RuntimeError:pass
        else:raise RuntimeError('stale grant')
    for fil in (b'/files/a.js?q',b'/files/a.js#fragment',b'//example.invalid/file.js',
                b'/files/../x.js',b'https://other.invalid/test.js',b'/api/data'):
        require(not plan(example(SCRIPT.replace(b'/files/build.one.js',fil)),cmd,digest)[0])
    for bad in (SCRIPT.replace(b'Qmx1ZQ==',b'YWJj'),SCRIPT.replace(b'defer',b'crossorigin="use-credentials"'),
                SCRIPT.replace(b'defer',b'type="module"')):
        require(not plan(example(bad),cmd,digest)[0])
    require(not plan(example(SCRIPT,POLICY.replace("'self'","'none'")),cmd,digest)[0])
    for raw,reason in [(SCRIPT.replace(b'.js',b'.js?a'),'query'),
                       (SCRIPT.replace(b'.js',b'.js#b'),'fragment'),
                       (SCRIPT.replace(b'/files/',b'https://other.invalid/'),'not an absolute local path'),
                       (SCRIPT.replace(b'defer',b'type="module"'),'not a classic script')]:
        chosen,hints=plan(example(raw),cmd,digest)
        require(not chosen and hints['first_decline']==reason)
    require(len(plan(example(SCRIPT*9),cmd,digest)[0])==7)
    print("PASS discovery, changed-document, integrity of manifest binding, same-origin and URI limits",flush=True)

if __name__=='__main__':
    require(sys.argv[1:] in ([],['--inventory']))
    digest=iso.executable_id(SCAN)
    cmd=invocation(SCAN)
    check(cmd,digest)
    if len(sys.argv)>1:
        for target in ('watch','search'):
            doc,_=acquire(target)
            print(target,plan(bytes(doc),cmd,digest)[1],flush=True)
