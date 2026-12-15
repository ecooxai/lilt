#!/usr/bin/python3
"""Independent fixture inputs. No runtime switch, external JS or live data."""
from datetime import datetime,timezone
from pathlib import Path
import hashlib,json,sys
import bundle,lineage,operand
from manifest import ROOT,ORIGIN,SCRIPT,example,SCAN,plan,validate
from box import require,probe,invocation,iso

BINARY=(ROOT/'lilt-flow').resolve()
APIS=json.loads('['+Path(__file__).with_name('interfaces.inc').read_text().rstrip().rstrip(',')+']')
require(len(APIS)==216 and len(set(APIS))==216)
AREA=APIS.index('HTMLAreaElement')+1
WINDOW,OBJECT,DATA,SLOW,LITERAL,UNKNOWN,OMITTED,DETACHED,INDEXED,RESULT,GLOBAL,ESCAPE=range(217,229)
READS=operand.KINDS+("local assignment result",)
DESCRIPTIONS=['no origin']+APIS+[
    'other missing window property','absent object member','undefined data property',
    'slow path/accessor returned undefined','literal undefined','untracked',
    'not supplied','non-live reference','computed read','call result','global identifier','mapped or indirect reference']
def inputs():
    baseline=operand.inputs()
    labels=dict(named=OBJECT,computed=INDEXED,literal=LITERAL)
    labels.update({'global':GLOBAL,'return':LITERAL,'method receiver':OBJECT,
                   'member getter':SLOW,'setter called before use':SLOW,'browser interface':AREA})
    for row in baseline:
        row['origin']=labels.get(row['name'],WINDOW if row['expected'] else 0)
    def add(name,body,expected,origin,chrome='TypeError'):
        baseline.append(dict(name=name,program='void 0;',expected=expected,origin=origin,chrome=chrome,
                             before=operand.f(body),first=False,defer=True))
    ready=operand.READY
    def area(name,body,expected,origin=AREA):
        add(name,body,expected,origin,'Rendered')
    # Two globals in alternating orders and an object with the same name
    # prevent treating the most recently missed name as the source.
    area('direct','if(window.HTMLAreaElement.prototype){'+ready+'}',5)
    area('double local','const a=window.HTMLAreaElement,b=a;window.Decoy;if(b.prototype){'+ready+'}',1)
    area('last formal','function mount(d,q){if(q.prototype){'+ready+'}}mount(0,window.HTMLAreaElement);',2)
    area('live capture','const a=window.HTMLAreaElement;function mount(){if(a.prototype){'+ready+'}}mount();',3)
    area('return path','function load(){return window.HTMLAreaElement;}if(load().prototype){'+ready+'}',7)
    area('alias after regex',operand.PAD+operand.DECOY+'let n=window.HTMLAreaElement;if(n.prototype){'+ready+'}',1)
    area('computed interface','const k="HTMLAreaElement";if(window[k].prototype){'+ready+'}',6,INDEXED)
    area('opaque getter','const o={get api(){return window.HTMLAreaElement;}};if(o.api.prototype){'+ready+'}',5,SLOW)
    area('closure after owner exits','function mount(){let a=window.HTMLAreaElement;return ()=>{if(a.prototype){'+ready+'}}}const later=mount();later();',3,DETACHED)
    area('not last formal','function mount(q,x){if(q.prototype){'+ready+'}}mount(window.HTMLAreaElement,1);',2,UNKNOWN)
    add('reversed aliases','const a=window.ExampleAbsent;window.HTMLAreaElement;a.prototype;',1,WINDOW)
    add('ordinary object','window.HTMLAreaElement;const n={};n.HTMLAreaElement.prototype;',5,OBJECT)
    add('property present','const n={HTMLAreaElement:void 0};n.HTMLAreaElement.prototype;',5,DATA)
    add('overwritten','let a=window.HTMLAreaElement;a=window.AnotherMissing;a.prototype;',10,WINDOW)
    add('overwritten literal','let a=window.HTMLAreaElement;a=void 0;a.prototype;',10,LITERAL)
    add('missing parameter','function load(a){a.prototype;}load();',2,OMITTED)
    add('closure overwrite','let a=window.HTMLAreaElement;function nested(){a=window.AnotherMissing;}nested();a.prototype;',1,WINDOW)
    add('catch unrelated','try{window.HTMLAreaElement.prototype;}catch{}({}).other.prototype;',5,OBJECT)
    add('no behavior change','const a=window.ExampleAbsent;if(a===undefined&&Object.is(a,void 0)&&!a&&typeof a==="undefined"&&JSON.stringify([a])==="[null]"){'+ready+'}',0,0,'Rendered')
    return baseline

def tag(field):
    family,origin,frame=(field>>n&255 for n in (8,16,24))
    if family==25 and 45<=frame<=54 and 1<=origin<=228:return frame-44,origin
    return 0,0

def main():
    require(len(sys.argv)==1,'no arguments or live inputs')
    started=datetime.now(timezone.utc).isoformat()
    rows=inputs();version=operand.reference(rows)
    fixed=bundle.pin();digest=iso.executable_id(BINARY)
    scmd,normal,candidate=map(invocation,(SCAN,bundle.BINARY,BINARY))
    def ids():
        require(bundle.pin()==fixed and iso.executable_id(BINARY)==digest,'identity changed')
    out={};miss=[]
    for r in rows:
        ids()
        inline=b'<script nonce="Qmx1ZQ==">'+r['before'].encode()+b'</script>'
        external=SCRIPT if r['defer'] else SCRIPT.replace(b' defer',b'')
        doc=example(external+inline if r['first'] else inline+external,policy=lineage.POLICY)
        grant,_=plan(doc,scmd,fixed[SCAN.name]);require(len(grant)==1)
        blob=bundle.final(doc,[bundle.record(ORIGIN+validate(doc,grant[0]),r['program'].encode())])
        base=probe(bundle.BINARY,normal,fixed[bundle.BINARY.name],blob)
        new=probe(BINARY,candidate,digest,blob)
        ids()
        name=r['name']
        require(base[:15]==new[:15] and base[16:]==new[16:] and base[15]&65535==new[15]&65535,
                (name,'behavioral mismatch'))
        require(base[:5]==(0,2,2,0,0) and base[7]==2 and base[6]&7==7,(name,'dispatch'))
        kind,origin=tag(new[15])
        require(kind or base==new,(name,'unauthorized output'))
        state='TypeError family' if base[5]==1 and base[9]==25 else 'Rendered' if not base[5] and base[6]&31==31 else 'other'
        expected='TypeError family' if r['expected'] or r['chrome']=='TypeError' else 'Rendered'
        same=state.split()[0]==r['chrome']
        out[name]=dict(sha256=hashlib.sha256(blob).hexdigest(),chrome=r['chrome'],lilt=state,
                       outcome_class_matches=same,operand=READS[kind],origin=DESCRIPTIONS[origin])
        if state!=expected or (kind,origin)!=(r['expected'],r['origin']):
            miss.append((name,state,kind,origin,r['expected'],r['origin']))
    for v in miss:print('CHECK',*v,flush=True)
    require(not miss,'unexpected trace; no evidence promoted')
    result=dict(start=started,end=datetime.now(timezone.utc).isoformat(),chrome=version,
        scope='Independently generated local controls only. No public scripts, V8 retry or new privileges. The observer is not a shipping browser. Output is a bounded category, not proof of the logical dependency.',
        pins={**fixed,BINARY.name:digest},cases=out)
    Path('tmp/flow-controls.json').write_text(json.dumps(result,indent=2)+'\n')
    print('PASS',len(rows),'fixed traces;',sum(v['outcome_class_matches'] for v in out.values()),'same outcome classes as Chrome;',version,flush=True)
if __name__=='__main__':main()
