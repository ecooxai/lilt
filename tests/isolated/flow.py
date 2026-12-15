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
(IDX_WINDOW,IDX_WINDOW_DATA,IDX_MISS,IDX_INTEGER,IDX_ARRAY,IDX_SLOT,IDX_VALUE,
 IDX_ACCESS,IDX_OTHER,IDX_PRIMITIVE,IDX_TYPED,IDX_SYMBOL)=range(229,241)
READS=operand.KINDS+("local assignment result",)
DESCRIPTIONS=['no origin']+APIS+[
    'other missing window property','absent object member','undefined data property',
    'slow path/accessor returned undefined','literal undefined','untracked',
    'not supplied','non-live reference','computed read','call result','global identifier','mapped or indirect reference',
    'missing global via index','global undefined data via index','absent member via index',
    'absent integer property','absent array entry or member','undefined dense entry',
    'undefined indexed data','indexed accessor','other or exotic indexed read',
    'missing property on primitive','typed array bounds','absent symbol property']
require(len(DESCRIPTIONS)==241)
def inputs():
    baseline=operand.inputs()
    labels=dict(named=OBJECT,computed=IDX_MISS,literal=LITERAL)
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
    area('computed interface','const k="HTMLAreaElement";if(window[k].prototype){'+ready+'}',6,AREA)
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
    # These cases share identical failure syntax. Global aliases, inherited
    # reads, proxies, coerced keys and arrays must not be conflated.
    for name,body,step,owner in [
        ('global alias','const ctx=globalThis,k=["HTML","AreaElement"].join(""),h=ctx[k];',1,AREA),
        ('key catalog after regex',operand.PAD+operand.DECOY+'const k="HTMLAreaElement",a=window[k],h=a;window.ExampleAbsent;',1,AREA),
        ('coercion with decoy','let n=0;const k={[Symbol.toPrimitive](){n++;window.ExampleAbsent;return "HTMLAreaElement"}};const h=window[k];if(n!==1)throw RangeError();',1,AREA),
        ('getter forwarding inner index','const k="HTMLAreaElement",o={get [k](){return window[k]}},h=o[k];',1,IDX_ACCESS),
        ('proxy forwarding inner index','const k="HTMLAreaElement",o=new Proxy(window,{get(t,n){return t[n]}}),h=o[k];',1,IDX_OTHER)]:
        area(name,body+'if(h.prototype){'+ready+'}',step,owner)
    area('inherited object','const o=Object.create(window),k="HTMLAreaElement",h=o[k];if(h.prototype){'+ready+'}',1,IDX_MISS)
    area('index as argument','const k="HTMLAreaElement";function apply(h){if(h.prototype){'+ready+'}}apply(window[k]);',2)
    area('index via capture','let k="HTMLAreaElement",s=window[k];function apply(){if(s.prototype){'+ready+'}}apply();',3)
    area('index via return','function pick(x){return window[x]}if(pick("HTMLAreaElement").prototype){'+ready+'}',7)
    for name,body,owner in [
        ('unknown global','const k="LiltDemoUnavailable",h=window[k];',IDX_WINDOW),
        ('different case','const k="htmlAreaElement",h=window[k];',IDX_WINDOW),
        ('undefined on window','const k="LiltDemo";window[k]=undefined;const h=window[k];',IDX_WINDOW_DATA),
        ('property defined on global','const k="LabOwn";Object.defineProperty(window,k,{value:void 0});const h=window[k];',IDX_WINDOW_DATA),
        ('deleted global','const k="LabOwn";window[k]=3;delete window[k];const h=window[k];',IDX_WINDOW),
        ('object key match','const o={},k="HTMLAreaElement",h=o[k];',IDX_MISS),
        ('function key match','const o=()=>{},k="HTMLAreaElement",h=o[k];',IDX_OTHER),
        ('primitive key match','const o=12,k="HTMLAreaElement",h=o[k];',IDX_PRIMITIVE),
        ('prior global lookup','const k="HTMLAreaElement",o={};window[k];const h=o[k];',IDX_MISS),
        ('prior global caught','const k="HTMLAreaElement",o={};try{window[k].prototype}catch{}const h=o[k];',IDX_MISS),
        ('no prototype','const k="HTMLAreaElement",o=Object.create(null),h=o[k];',IDX_MISS),
        ('symbol same description','const k=Symbol("HTMLAreaElement"),h=window[k];',IDX_SYMBOL),
        ('indexed undefined','const k="HTMLAreaElement",h=({[k]:void 0})[k];',IDX_VALUE),
        ('inherited undefined','const k="HTMLAreaElement",o=Object.create({[k]:void 0}),h=o[k];',IDX_VALUE),
        ('array out of range','const j=4,o=[Array],h=o[j];',IDX_ARRAY),
        ('undefined array entry','const j=1,o=[Array,void 0],h=o[j];',IDX_SLOT),
        ('absent integer property','const j=2,o={},h=o[j];',IDX_INTEGER),
        ('typed array out of range','const j=2,o=new Uint8Array(1),h=o[j];',IDX_TYPED),
        ('reentrant accessor','let n=0;const k="HTMLAreaElement",o={get [k](){n++;try{window[k].prototype}catch{}return undefined}};const h=o[k];if(n!==1)throw RangeError();',IDX_ACCESS)]:
        add(name,body+'h.prototype;',1,owner)
    add('getter and conversion exactly once',
        'let a=0,b=0,p=0;const key={toString(){a++;return "q"}};'
        'const o={get q(){b++;return undefined}},m=new Proxy(o,{get(t,k){p++;return t[k]}});'
        'const h=m[key];if(a===1&&b===1&&p===1&&h===undefined){'+ready+'}',0,0,'Rendered')
    return baseline

def tag(field):
    family,origin,frame=(field>>n&255 for n in (8,16,24))
    if family==25 and 45<=frame<=54 and 1<=origin<=240:return frame-44,origin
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
