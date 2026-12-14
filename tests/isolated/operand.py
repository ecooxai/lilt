#!/usr/bin/python3
"""Independent JS semantic probes. No third-party source or URL arguments.
Run via tests/monitor.py, with the isolated baseline + numeric observers built.
"""
from pathlib import Path
from datetime import datetime,timezone
import tempfile,subprocess,json,sys,hashlib
import bundle,lineage
from manifest import ROOT,ORIGIN,SCRIPT,example,SCAN,plan,validate
from box import require,probe,invocation,iso

BINARY=(ROOT/'lilt-operand').resolve()
KINDS=('unclassified','local read','argument read','captured binding','global binding',
       'named member','indexed member','call result','literal undefined','other instruction')
READY='document.getElementById("marker").textContent="Ready";document.title="Rendered";'
ALIAS='const h=window.ExampleAbsent;if(document)h.prototype;'
PAD='const catalog=['+','.join('"tone%05d"'%i for i in range(6400))+'];'
DECOY="const quote=/['a]/;"
WRITER='window.ExampleAbsent=function(){};'
COMPLETES='const h=window.ExampleAbsent;if(h.prototype){'+READY+'}'
# Nothing in these expressions is based on a third-party script. Minified
# inputs are generated here to exercise our own runtime and error transport.
def f(body):return '(()=>{'+body+'})();'
def inputs():
    items=[]
    def add(name,program,expected,chrome='TypeError',*,before='void 0;',first=False,defer=True):
        items.append(dict(name=name,program=program,expected=expected,chrome=chrome,
                          before=before,first=first,defer=defer))
    add('local',f(ALIAS),1)
    add('formal','!function(h){h.prototype}(window.ExampleAbsent);',2)
    add('captured','!function(h){function n(){h.prototype}n()}(window.ExampleAbsent);',3)
    add('global','window.ExampleAbsent=void 0;ExampleAbsent.prototype;',4)
    add('named',f('const o={};o.dep.prototype;'),5)
    add('computed',f('const o={},k="dep";o[k].prototype;'),6)
    add('return',f('function load(){}load().prototype;'),7)
    add('literal',f('(void 0).prototype;'),8)
    add('method receiver',f('const o={};o.dep.prototype();'),5)
    add('member getter',f('const o={get dep(){'+READY+'return undefined;}};o.dep.prototype;'),5)
    add('nested getter',f('const o={get dep(){return window.ExampleAbsent.prototype;}};o.dep;'),5)
    add('many arguments','!function(a,b,c,d,e,f,h){h.prototype}(1,2,3,4,5,6,window.ExampleAbsent);',2)
    add('unicode before',f('const note="🍃";'+ALIAS),1)
    add('regex before',f(DECOY+ALIAS),1)
    add('template expression',f('const h=window.ExampleAbsent;const s=`tag${h.prototype}`;'),1)
    add('minified catalog',f(PAD+ALIAS),1)
    add('minified catalog with regex',f(PAD+DECOY+ALIAS),1)
    add('minified argument',f(PAD+DECOY+'function g(q){q.prototype}g(window.ExampleAbsent);'),2)
    add('same-line second read',f('let p=Array,q=window.ExampleAbsent;p.prototype;q.prototype;'),1)
    add('setter called before use',f('const o={set dep(x){document.title="setter";}};'
         'o.dep=Array;o.dep.prototype;'),5)
    add('caught then different read',f('try{window.ExampleAbsent.prototype}catch{}'+ALIAS),1)
    add('caught only',f('try{window.ExampleAbsent.prototype}catch{}'+READY),0,'Rendered')
    add('caught then unrelated',f('try{window.ExampleAbsent.prototype}catch{}window.ExampleAbsent.other;'),0)
    add('propagated string',f('try{window.ExampleAbsent.prototype}catch{}'
         'throw TypeError("cannot read property \'prototype\' of undefined");'),0)
    add('valid prototype',f('if(HTMLElement.prototype){'+READY+'}'),0,'Rendered')
    add('browser interface',f('const h=window.HTMLAreaElement;if(document&&h.prototype){'+READY+'}'),1,'Rendered')
    add('provider deferred',WRITER,1,before=f(COMPLETES),first=True)
    add('provider synchronous',WRITER,0,'Rendered',before=f(COMPLETES),first=True,defer=False)
    # Local file external script errors are opaque in Chrome. Throwing
    # programs run inline in BOTH engines. Deferred vs synchronous support
    # code keeps its genuine external-script position and flag.
    for row in items:
        if not row["first"]:
            row["program"],row["before"]=row["before"],row["program"]
    return items

def reference(rows):
    # Chrome's native error event supplies a class, not a stack or message.
    # Never evaluate or ship any site-provided JS in this comparison.
    with tempfile.TemporaryDirectory(dir='tmp') as name:
        scratch=Path(name).resolve()
        manifest={}
        for n,r in enumerate(rows):
            stem='fixture'+str(n);manifest[stem]=stem+'.html'
            (scratch/(stem+'.js')).write_text(r['program'])
            marker='<title>pending</title><body><div id="marker">Initial</div>'
            control=('<script>window.addEventListener("error",e=>{document.title='
                     'e.error instanceof TypeError?"TypeError":"other";});</script>')
            inline='<script>'+r['before']+'</script>'
            external='<script src="'+stem+'.js"'+(' defer' if r['defer'] else '')+'></script>'
            page='<!doctype html><meta charset=utf-8>'+marker+control+(external+inline if r['first'] else inline+external)
            (scratch/(stem+'.html')).write_text(page)
        (scratch/'cases.json').write_text(json.dumps(manifest))
        subprocess.run(['node','tools/wpt-dom/chrome.mjs',scratch.as_uri(),str(scratch/'cases.json'),str(scratch)],
                       timeout=50,check=True)
        for idx,(key,r) in enumerate(zip(manifest,rows)):
            got=json.loads((scratch/(key+'.json')).read_text())
            require(got==r['chrome'],('Chrome semantic control',idx,r['name'],got))
        return (scratch/'version.txt').read_text()

def category(field):
    why,code,frame=(field>>k&255 for k in (8,16,24))
    if why==25 and frame==44 and 1<=code<=9:return code
    return 0

def run():
    require(len(sys.argv)==1,'no arguments or live inputs')
    rows=inputs()
    version=reference(rows)
    fixed=bundle.pin()
    digest=iso.executable_id(BINARY)
    previous=iso.executable_id(lineage.BINARY)
    scmd,normal,candidate,words=map(invocation,(SCAN,bundle.BINARY,BINARY,lineage.BINARY))
    def ids():
        require(bundle.pin()==fixed and iso.executable_id(BINARY)==digest and
                iso.executable_id(lineage.BINARY)==previous,'binary identity changed')
    results={};fail=[]
    for r in rows:
        ids()
        inline=b'<script nonce="Qmx1ZQ==">'+r['before'].encode()+b'</script>'
        external=SCRIPT if r['defer'] else SCRIPT.replace(b' defer',b'')
        doc=example(external+inline if r['first'] else inline+external,policy=lineage.POLICY)
        picks,_=plan(doc,scmd,fixed[SCAN.name]);require(len(picks)==1)
        source=r['program'].encode()
        blob=bundle.final(doc,[bundle.record(ORIGIN+validate(doc,picks[0]),source)])
        base=probe(bundle.BINARY,normal,fixed[bundle.BINARY.name],blob)
        old=probe(lineage.BINARY,words,previous,blob)
        new=probe(BINARY,candidate,digest,blob)
        ids()
        name=r['name']
        require(base[:15]==old[:15]==new[:15] and base[16:]==old[16:]==new[16:] and
                base[15]&65535==old[15]&65535==new[15]&65535,(name,'worker behavior changed'))
        require(base[:5]==(0,2,2,0,0) and base[7]==2 and base[6]&7==7,(name,'dispatch'))
        status='undefined family' if base[5]==1 and base[9]==25 else 'Rendered' if not base[5] and base[6]&31==31 else 'other'
        expected=r['expected']
        kind=category(new[15])
        compatible=(status=='Rendered' and r['chrome']=='Rendered') or (status=='undefined family' and r['chrome']=='TypeError')
        ok=(status==('undefined family' if expected or r['chrome']=='TypeError' else 'Rendered') and
            expected==kind and (kind or base==new))
        results[name]=dict(bytes=max(len(source),len(r['before'].encode())),sha256=hashlib.sha256(blob).hexdigest(),chrome=r['chrome'],
                lilt=status,same_outcome_class=compatible,operand=KINDS[kind],lexical=lineage.describe(old[15]))
        print(name,status,'operand',kind,'wanted',expected,'old',lineage.describe(old[15]),flush=True)
        if not ok:fail.append(name)
    require(not fail,('unconfirmed expected operand or outcome',fail))
    require({key for key,v in results.items() if not v['same_outcome_class']}=={'browser interface'},
            'baseline browser-interface gap changed; review expected comparisons intentionally')
    for key in ('regex before','minified catalog with regex','minified argument','template expression'):
        require(results[key]['lexical'][0]=='opaque' and results[key]['operand'] in ('local read','argument read'),
                key+' did not distinguish the lexical ambiguity')
    out=dict(kind='Independent fixture controls only; not WPT, no real site, no sender/constructor identity claim.',
             time=datetime.now(timezone.utc).isoformat(),chrome=version,sha256={**fixed,BINARY.name:digest,lineage.BINARY.name:previous},
             cases=results)
    Path('tmp/operand-controls.json').write_text(json.dumps(out,indent=2)+'\n')
    print('PASS',len(rows),'paired fixtures;',sum(v['same_outcome_class'] for v in results.values()),'same coarse outcomes as Chrome;',version)
if __name__=='__main__':
    run()
