#!/usr/bin/python3
"""Disconnected assembly controls. The sole document label is a test value.
No downloader, public source, credentials, real device or user display is used.
"""
from pathlib import Path
from dataclasses import replace
from time import monotonic
import json,os,struct
import verify as v
import partial as p
import assembly as a
from display import host,require,run_private
from manifest import SEARCH
from bundle import record

ROOT=Path('build/isolated/bound').resolve()
OUT=Path('tmp/bound96').resolve()
TAG='type="application/json" id="catalog"'
JS="window.chain=7;"
ADDR='/fixture/west.js'
COMMIT=p.tag(p.FINISH.replace('GOAL','7'))
TRIP=p.tag(p.TRIP,'nonce="NotTheNonce"')
START=p.ext(ADDR,JS)
SKIP=p.ext('https://absent.invalid/news.js')
FIRST=record(a.ORIGIN+ADDR.encode(),JS.encode())
def setup(out):
    # Share only the verifier for binary membership and passive dependency checks.
    require(not ROOT.is_symlink() and ROOT.stat().st_uid==os.geteuid() and not ROOT.stat().st_mode&0o077,
            'private package directory')
    pins=p.setup(out,profile='bound')
    require(all(not x.is_symlink() and x.is_file() and x.stat().st_uid==os.geteuid() for x in ROOT.iterdir()),
            'unexpected artifact')
    return pins

def page(body,policy=p.PROFILE,address=a.WATCH):
    framed=bytearray(v.packet(p.INITIAL+body+p.END,page=address.decode(),policy=policy))
    struct.pack_into('=I',framed,4,2)
    return bytes(framed)

def discover(doc):return a.discover(doc,monotonic()+20)
def assemble(body,assets=(FIRST,),policy=p.PROFILE):
    return a.bind(discover(page(body,policy)),assets)
def dense(failing=False):
    # Tiny original source programs. No third-party material.
    text=p.tag('{"collection":8}',TAG)
    text+=p.tag('window.chain=JSON.parse(document.getElementById("catalog").text).collection;')
    for n in range(38):
        code='window.chain++;'
        if failing and n==5:code+='let box={};box.item.prototype;'
        text+=p.tag(code)
    assets=[]
    for n in range(7):
        if n==3:text+=SKIP
        path='/fixture/book'+str(n)+'.js'
        code='window.chain=(window.chain==='+str(46+n)+'?window.chain+1:-1);'
        text+=p.ext(path,code)
        assets.append(record(a.ORIGIN+path.encode(),code.encode()))
    text+=p.tag(p.FINISH.replace('GOAL','53'))
    return page(text),tuple(assets)

def observe(name,packet):
    # No expected status, script count, mutation, color or error type.
    # Parent and guest verify the packet independently. The private
    # observer accepts only a complete refusal or two exact RGB surfaces.
    row=v.test(name,packet,refuse=None,bound=True)
    require(row['closed'],'unclean surface')
    if row['rc']==4:
        require(not row['frames'] and not row['mapped'],'display on refusal')
        return row
    require(not row['rc'] and row['mapped'] and len(row['frames'])==2 and
            all(x['matched_source_rgb'] for x in row['frames']),'missing render')
    row['pixel_change']=row['frames'][0]['rgb']!=row['frames'][1]['rgb']
    return row

def main():
    began=host.now()
    pins=setup(OUT)
    rows=[];rejections=[]
    def failed(name,fn):
        try:fn()
        except (RuntimeError,UnicodeDecodeError):rejections.append(name)
        else:raise RuntimeError('producer accepted '+name)
    def ok(name,packet,counts,first=0,unchanged=False):
        def check(img,i,meta,stats):
            changed=i and not unchanged
            require(stats['decision'][:3]==[0,counts[1],first] and meta['matched_source_rgb'],'dispatch')
            v.check_points(img,[(16,12),(64,152),(686,151),(763,151)],
                 ['#123748','#136555' if changed else '#825a47',
                  '#136555' if changed else '#f5f4ed','#f5f4ed'],meta)
        row=v.test(name,packet,count=counts[1],errors=int(bool(first)),selection=counts,
                   check=check,bound=True)
        require(row['closed'] and row['mapped'] and len(row['frames'])==2 and
                (row['frames'][0]['rgb']==row['frames'][1]['rgb'])==unchanged,'bad paired surface')
        rows.append(row)
    def rejected(name,packet,rc=3):
        row=v.test(name,packet,refuse=rc,bound=True)
        require(row['closed'] and not row['mapped'] and not row['frames'],'mapped on refusal')
        if rc==4:require(not row['decision'][1],'should decline before dispatch')
        rows.append(row)
    plain=page(START+COMMIT)
    q=discover(plain)
    good=a.bind(q,(FIRST,))
    ok('approved',good,(2,2,0,0))
    ok('separate-denials',assemble(TRIP+SKIP+START+COMMIT),(4,2,0,2))
    doc,items=dense()
    many=discover(doc)
    body=a.bind(many,items)
    ok('ordered',body,(48,47,0,1))
    doc2,items2=dense(True)
    ok('ordinary-script-error',a.bind(discover(doc2),items2),(48,47,0,1),first=7)
    ok('same-pixels',assemble(START+p.tag('document.title="Internal title";')),(2,2,0,0),unchanged=True)
    require(len({r['frames'][0]['rgb'] for r in rows})==1 and
            len({r['frames'][1]['rgb'] for r in rows[:-1]})==1,'inconsistent control')
    # Repeat without any advance knowledge of source counts or appearance.
    blind=observe('blind-errors',a.bind(discover(doc2),items2))
    require(blind['pixel_change'] and blind['errors']==1 and blind['decision']==[0,47,7,25] and
            [x['rgb'] for x in blind['frames']]==[x['rgb'] for x in rows[3]['frames']],
            'unexpected first issue or changed output')
    rows.append(blind)
    steady=observe('blind-noop',assemble(START+p.tag('document.title="Internal title";')))
    require(not steady['pixel_change'] and steady['decision']==[0,2,0,0],'identical visual')
    rows.append(steady)
    declined=observe('blind-decline',a.bind(q,(record(a.ORIGIN+ADDR.encode(),JS.encode()+b' '),)))
    require(declined['rc']==4 and not declined['decision'][1],'late integrity refusal')
    rows.append(declined)
    failed('identity',lambda:discover(page(START,address=SEARCH)))
    failed('extra-parameter',lambda:discover(page(START,address=a.WATCH+b'&test=1')))
    failed('private-label',lambda:discover(page(START,address=v.PAGE.encode())))
    failed('no-authority',lambda:discover(page(SKIP)))
    failed('cross-policy',lambda:discover(page(START,p.PROFILE+", script-src 'none'")))
    failed('more-than-seven',lambda:discover(page(START*8)))
    failed('expired',lambda:a.bind(replace(q,due=monotonic()-1),(FIRST,)))
    failed('excess-window',lambda:a.bind(replace(q,due=monotonic()+30),(FIRST,)))
    failed('changed-policy',lambda:a.bind(replace(q,document=plain.replace(b'base-uri',b'base-URI')),(FIRST,)))
    failed('changed-markup',lambda:a.bind(replace(q,document=plain.replace(b'West Quay',b'West Port')),(FIRST,)))
    failed('changed-tag',lambda:a.bind(replace(q,grants=(replace(q.grants[0],end=q.grants[0].end-1),)),(FIRST,)))
    failed('mismatched-asset',lambda:a.bind(q,(FIRST.replace(b'west.js',b'east.js'),)))
    failed('wrong-order',lambda:a.bind(many,items[::-1]))
    failed('missing',lambda:a.bind(many,items[:-1]))
    failed('extra',lambda:a.bind(q,(FIRST,FIRST)))
    failed('redirect',lambda:a.bind(q,(record(a.ORIGIN+ADDR.encode(),b'1',hop=1),)))
    failed('mime',lambda:a.bind(q,(record(a.ORIGIN+ADDR.encode(),b'1',mime=b'text/plain'),)))
    failed('no-body',lambda:a.bind(q,(record(a.ORIGIN+ADDR.encode(),b''),)))
    failed('range',lambda:a.approve(q,0,FIRST,len(FIRST)-1))
    # The policy and body are distinct UTF-8 fields, never one string.
    joined=record(a.ORIGIN+ADDR.encode(),b'\xc2\x80')
    fields=list(struct.unpack_from('=6I',joined))
    fields[4]=fields[5]=1
    failed('field-borders',lambda:a.approve(q,0,struct.pack('=6I',*fields)+joined[24:],a.ASSET))
    refused=observe('unavailable-before',assemble('<p>山</p>'+START+COMMIT))
    require(refused['decision']==[5,0,0,0] and refused['rc']==4,'incomplete preflight text')
    rows.append(refused)
    second=p.tag('document.getElementById("stage").textContent="山";')
    refused=observe('unavailable-after',assemble(START+second))
    require(refused['decision']==[8,2,0,0] and refused['rc']==4,'incomplete committed text')
    rows.append(refused)
    # Independent receiver checks; first the fixed ABI and checksums, then
    # an internally consistent envelope that fails the confined DOM policy.
    rejected('missing-descriptor',good[:-a.SEAL])
    rejected('expired-at-receiver',good[:-8]+bytes(8))
    rejected('excess-at-receiver',good[:-8]+struct.pack('=Q',int((monotonic()+30)*1000000)))
    rejected('extra-input',good+b'!')
    rejected('modified-document',good.replace(b'West Quay',b'West Port'))
    rejected('different-authority',good.replace(a.WATCH,a.WATCH[:-1]+b'A',1))
    rejected('mismatched-source',good.replace(JS.encode(),b'window.chain=9;',1))
    def change(offset):
        raw=bytearray(good);raw[len(raw)-a.SEAL+offset]^=1;return bytes(raw)
    for name,offset in [('version',4),('count',12),('total',16),('doc-hash',24),('bundle-hash',56),
                        ('ordinal',88),('begin',92),('end',96),('reference-hash',100),
                        ('asset-hash',132),('unused-entry',164)]:rejected(name,change(offset))
    rejected('sri-independent',a.bind(q,(
        record(a.ORIGIN+ADDR.encode(),JS.encode()+b' '),)),4)
    # Empty state-with-src is forbidden despite a fully authorized sibling.
    rejected('malformed-state',assemble(p.tag('{}',TAG+' src="/fixture/data"')+START+COMMIT),4)
    # Correct digest of the wrong span is still rejected against the DOM.
    raw=bytearray(good)
    begin,end=q.grants[0].start,q.grants[0].end
    html=a.split(plain)[0]
    struct.pack_into('=I',raw,len(raw)-a.SEAL+92,begin-1)
    raw[len(raw)-a.SEAL+100:len(raw)-a.SEAL+132]=a.sha(html[begin-1:end])
    rejected('wrong-span',bytes(raw),4)
    # The declared metadata differs from actual parser dispositions.
    raw=bytearray(good)
    struct.pack_into('=2I',raw,len(raw)-a.SEAL+16,2,1)
    rejected('wrong-declared-denials',bytes(raw),4)
    require(setup(OUT)==pins and not v.alive(),'package drift or leftover UI')
    report=dict(began=began,ended=host.now(),pins=pins,scanner=q.scanner,producer_declines=rejections,
        profiles=rows,scope='Hand-authored offline v5 only. No acquisition, login, remote code or media.')
    (OUT/'checks.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS producer refusals',len(rejections),'display profiles',len(rows),'exact readbacks',
          sum(len(row['frames']) for row in rows),'private surface closed')
if __name__=='__main__':run_private(__file__,main)
