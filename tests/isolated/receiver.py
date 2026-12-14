#!/usr/bin/python3
"""Synthetic only. Compare error classification, not a script rewriter.
No arguments, no external input, no HTTP. The origin in example() is a
fixed fixture tag. Both processes lack filesystem, device and egress rights.
"""
from datetime import datetime,timezone
from pathlib import Path
import json,sys
from box import require,iso,probe,invocation
from manifest import ROOT,SCAN,ORIGIN,SCRIPT,example,plan,validate
import bundle

BINARY=(ROOT/'lilt-receiver').resolve()
KINDS=('unmapped','identifier','member','named global','bracket','named global bracket','parenthesized or call','unmapped dispatch')
SAMPLES=[
 ('name',1,'let ref;ref.prototype;'),
 ('alias',1,'const Temporary=({}).absent;Temporary.prototype;'),
 ('member',2,'const obj={};obj.missing.prototype;'),
 ('member side effects',2,'const obj={get data(){document.title="changed";return undefined}};obj.data.prototype;'),
 ('global',3,'window.UnknownThing.prototype;'),
 ('globalThis',3,'globalThis.NotHere.prototype;'),
 ('subscript',4,'const obj={};obj["absent"].prototype;'),
 ('global subscript',5,'const key="UnknownThing";window[key].prototype;'),
 ('call',6,'function absent(){} absent().prototype;'),
 # Computed keys may carry no explicit quoted receiver in the native
 # TypeError. In that case preserve the original "prototype" hint.
 ('computed prototype',0,'let a;a["prototype"];'),
 ('line and unicode',2,'const msg="☀🙂";\n({}).Absent.prototype;'),
 ('known label',0,'({}).HTMLIFrameElement.prototype;'),
 ('unrelated failure',0,'({}).querySelector();'),
 ('no error',0,'const ok=Function.prototype; document.title="control";'),
 ('unmapped',7,"throw \"cannot read property 'prototype' of undefined\";"),
 ('good standard',0,'if(!HTMLElement.prototype)throw Error(); document.title="verified";'),
]
POLICY="script-src 'strict-dynamic' 'nonce-Qmx1ZQ=='"

def run():
    require(len(sys.argv)==1,'this target has no live mode or external inputs')
    fixed=bundle.pin()
    digest=iso.executable_id(BINARY)
    cmd=invocation(bundle.BINARY)
    scmd=invocation(SCAN)
    candidate=invocation(BINARY)
    entries,_=plan(example(SCRIPT),scmd,fixed[SCAN.name])
    require(len(entries)==1)
    address=ORIGIN+validate(example(SCRIPT),entries[0])
    def unchanged():
        require(bundle.pin()==fixed and iso.executable_id(BINARY)==digest,'binary identity changed')
    details={}
    for name,want,program in SAMPLES:
        code=('(()=>{'+program+'})();').encode('utf-8')
        inline=b'<script nonce="Qmx1ZQ==">'+code+b'</script>'
        doc=example(inline+SCRIPT,policy=POLICY)
        blob=bundle.final(doc,[bundle.record(address,code)])
        unchanged()
        before=probe(bundle.BINARY,cmd,fixed[bundle.BINARY.name],blob)
        after=probe(BINARY,candidate,digest,blob)
        unchanged()
        require(before[:15]==after[:15] and after[:5]==(0,2,2,0,0) and
                after[7]==2 and after[6]&7==7,(name,'phase differential',before[:15],after[:15]))
        require(len(before)==len(after)==23)
        if not want:
            require(after==before,(name,'unrelated report changed'))
            require(after[5]==(0 if name in ('no error','good standard') else 2),name)
            if name=='computed prototype':
                require(bundle.explain(after[15:])==[[1,25,'prototype','inline'],[2,25,'prototype','external']],name)
            if name=='known label':
                labels=bundle.explain(after[15:])
                require(labels==[[1,25,'HTMLIFrameElement','inline'],[2,25,'HTMLIFrameElement','external']],name)
        else:
            require(after[5]==2 and not any(after[17:]),(name,'error count'))
            for slot in (0,1):
                old,new=before[15+slot],after[15+slot]
                key=(new>>16)&255
                require(old&65535==new&65535==((slot+1)|(25<<8)),(name,'order or family'))
                require((new>>24,key)==(6+slot,want),(name,slot,'category',new>>24,key,want))
        details[name]=dict(scripts=after[7],faults=after[5],hint=KINDS[want] if want else 'unchanged')
        print('matched',name,details[name],flush=True)
    data=dict(scope='Synthetic-only lexical hints; not proof of identity, execution cause or website compatibility.',
              utc=datetime.now(timezone.utc).isoformat(),sha256={**fixed,BINARY.name:digest},cases=details)
    Path('tmp/receiver-controls.json').write_text(json.dumps(data,indent=2)+'\n')
    print('PASS',len(details),'paired synthetic scripts (inline and external); identical phase and error order.')

if __name__=='__main__':
    run()
