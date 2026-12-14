#!/usr/bin/python3
"""No HTTP, no custom inputs. Compare two disconnected workers.

Both see byte-identical independent examples. Only on the first undefined
prototype load may a predeclared integer category replace the existing
label. No names, stack, source values, or program positions leave the box.
These labels describe syntax; never treat them as a dynamic dependency graph.
"""
from datetime import datetime,timezone
from pathlib import Path
import json,re,sys
from box import require,iso,probe,invocation
from manifest import ROOT,SCAN,ORIGIN,SCRIPT,example,plan,validate
import bundle

BINARY=(ROOT/'lilt-lineage').resolve()
POLICY="script-src 'strict-dynamic' 'nonce-Qmx1ZQ=='"
ROLES=('alias','formal','unresolved global','module','uninitialized','opaque')
ORIGINS=('unknown','standard spelling','other global spelling','member','call','import','local','computed')
WRITES=('not observed','prior','later','both','incomplete')

FIXED=re.findall(r'"([A-Za-z_0-9]+)"',Path(__file__).with_name('interfaces.inc').read_text())
require(len(FIXED)==len(set(FIXED))==216,'fixed vocabulary')

def spelling(number):
    why,kind,frame=(number>>j&255 for j in (8,16,24))
    return FIXED[kind-1] if why==25 and 1<=kind<=216 and 14<=frame<=43 else None

def describe(number):
    why,kind,frame=(number>>j&255 for j in (8,16,24))
    if spelling(number):
        role,order=divmod(frame-14,5)
        return ROLES[role],ORIGINS[1],WRITES[order]
    if not (why==25 and 1<=kind<=40 and 8<=frame<=13):
        return None
    source,order=divmod(kind-1,5)
    return ROLES[frame-8],ORIGINS[source],WRITES[order]

def run():
    require(len(sys.argv)==1,'synthetic only')
    fixed=bundle.pin()
    digest=iso.executable_id(BINARY)
    cmd,scmd,additional=map(invocation,(bundle.BINARY,SCAN,BINARY))
    details={}
    def unchanged():
        require(bundle.pin()==fixed and iso.executable_id(BINARY)==digest,'binary identity changed')
    def check(name,inline,external,expect=None,*,first=False,defer=True,faults=1,ready=False):
        text=b'<script nonce="Qmx1ZQ==">'+inline.encode()+b'</script>'
        node=SCRIPT if defer else SCRIPT.replace(b' defer',b'')
        doc=example(node+text if first else text+node,policy=POLICY)
        assets,_=plan(doc,scmd,fixed[SCAN.name])
        require(len(assets)==1,name)
        blob=bundle.final(doc,[bundle.record(ORIGIN+validate(doc,assets[0]),external.encode())])
        unchanged()
        a=probe(bundle.BINARY,cmd,fixed[bundle.BINARY.name],blob)
        b=probe(BINARY,additional,digest,blob)
        unchanged()
        require(len(a)==len(b)==23 and a[:15]==b[:15] and b[:6]==(0,2,2,0,0,faults) and
                b[7]==2 and b[6]&7==7,(name,'dispatch or commit differential',a[:15],b[:15]))
        require(a[16:]==b[16:] and a[15]&65535==b[15]&65535,(name,'fault order'))
        if ready:
            require(b[6]&31==31,(name,'marker not committed',b[6]))
        if expect is None:
            require(a==b,(name,'irrelevant expression reported as specific'))
        else:
            cls,kind,when=expect
            expected=(ROLES[cls-8],ORIGINS[kind],WRITES[when])
            require(describe(b[15])==expected,(name,describe(b[15]),expected))
        require(spelling(b[15])==('HTMLAreaElement' if name=='standard spelling' else None),name)
        require(name not in details)
        details[name]=dict(scripts=b[7],faults=b[5],ready=bool(b[6]&16),hint=describe(b[15]),standard=spelling(b[15]))
        print('ok',name,details[name],flush=True)

    harmless='void 0;'
    write='window.ExampleWidget=function(){};'
    reader=('const ref=window.ExampleWidget;if(ref.prototype){'
            'document.getElementById("marker").textContent="Ready";document.title="Rendered";}')
    # An identical declaration and consumer, with markup order held fixed.
    # Only defer toggles. One pair fails, the other commits a visible state.
    check('deferred provider',reader,write,(8,2,2),first=True)
    check('blocking provider',reader,write,first=True,defer=False,faults=0,ready=True)
    check('prior writer with undefined','window.ExampleWidget=undefined;',reader,(8,2,1))
    check('both sides','window.ExampleWidget=undefined;',reader+write,(8,2,3))
    check('same source later',harmless,reader+write,(8,2,2))
    check('same source ready',harmless,write+reader,faults=0,ready=True)
    check('bracket','const ctor=globalThis["ExampleWidget"];ctor.prototype;',write,(8,2,2))
    check('no writer',harmless,reader,(8,2,0))
    check('standard spelling',harmless,'const other=window.HTMLAreaElement; other.prototype;', (8,1,0))
    check('assignment chain','let start=window.ExampleWidget; const end=start;end.prototype;',write,(8,2,2))
    check('argument',harmless,'function view(n,q){q.prototype;} view(1,window.ExampleWidget);',(9,2,0))
    check('ambiguous calls',harmless,'function view(q){q.prototype;}view(window.One);view(window.Two);',(9,0,0))
    check('anonymous function',harmless,'(function(part){part.prototype;})(undefined);',(9,6,0))
    check('arrow',harmless,'(part=>{part.prototype;})(undefined);',(9,6,0))
    check('immediate argument',harmless,'(function(part){part.prototype;})(window.ExampleWidget);',(9,2,0))
    check('injected global',harmless,'(function(world){const V=world.ExampleWidget;V.prototype;})(window);',(8,2,0))
    check('global alias',harmless,'const w=globalThis;const v=w.ExampleWidget;v.prototype;',(8,2,0))
    check('lexical is not a property','const ExampleWidget=function(){};',reader,(8,2,0))
    check('global binding','window.ExampleWidget=undefined;','ExampleWidget.prototype;',(10,2,1))
    check('getter once','let hits=0;Object.defineProperty(window,"ExampleWidget",{get(){hits++;return undefined;}});'+reader,
          'if(hits!==1)throw Error();document.getElementById("marker").textContent="Ready";document.title="Rendered";',
          (8,2,0),ready=True)
    check('no initializer','let local;local.prototype;',harmless,(12,6,0))
    check('local value',harmless,'const local=undefined;local.prototype;',(8,6,0))
    check('computed global',harmless,'const key="ExampleWidget";const v=window[key];v.prototype;',(8,7,0))
    check('local member',harmless,'const obj={};const v=obj.hook;v.prototype;',(8,3,0))
    check('indirect chain',harmless,'window.Space={}; const item=window.Space.Widget;item.prototype;',(8,3,0))
    check('multiple candidates',harmless,'const item=window.HTMLAreaElement||window.Other;item.prototype;',(8,7,0))
    check('local call',harmless,'function lookup(){} const v=lookup();v.prototype;',(8,4,0))
    check('ignore decoys',harmless,'/* window.ExampleWidget = 1; */\n"window.ExampleWidget=1";'+reader,(8,2,0))
    check('two failures',reader,'let second;second.prototype;',(8,2,0),faults=2)
    check('recognized directly',harmless,'({}).HTMLIFrameElement.prototype;')
    check('other failure',harmless,'({}).querySelector();')
    check('works',harmless,'if(!HTMLElement.prototype)throw Error();',faults=0)
    report=dict(scope='Paired, independent synthetic controls. Syntax, not causation or site results.',
            utc=datetime.now(timezone.utc).isoformat(),sha256={**fixed,BINARY.name:digest},cases=details)
    Path('tmp/lineage-controls.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',len(details),'paired origin and scheduling controls; both dispatch and commit unchanged.')
if __name__=='__main__':
    run()
