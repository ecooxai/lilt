#!/usr/bin/python3
"""Local tests of the disconnected, non-executing C source inventory.
Only fixed standard names are eligible. This file takes no input or URL.
"""
from pathlib import Path
import json,re,subprocess,sys
from box import iso,probe,require,invocation
from manifest import ROOT,ORIGIN,SCAN,check,example,SCRIPT,validate,plan
import bundle

BINARY=(ROOT/'lilt-inventory').resolve()
LABELS=re.findall(r'^"([A-Za-z][A-Za-z0-9]+)",$',Path(__file__).with_name('vocabulary.inc').read_text(),re.M)
require(LABELS==sorted(set(LABELS)) and len(LABELS)==120)
BITS=['earlier','at step','global access','syntactic binding']
INLINE=b'<script nonce="Qmx1ZQ==">throw Error("not executed")</script>'

def decode(fields):
    require(len(fields)==23 and fields[0]==fields[5]==fields[7]==0 and fields[2]>=7,('source outcome',fields[:8]))
    tags={}
    for i,k in enumerate(LABELS):
        f=(fields[8+i//8]>>(4*(i%8)))&15
        if f:tags[k]=[bit for j,bit in enumerate(BITS) if f&(1<<j)]
    return dict(candidates=fields[1],accepted=fields[2],excluded=fields[3]+fields[4],
                inspected=fields[6]&7,current_external=bool(fields[6]&8),bare=bool(fields[6]&16),
                labels=tags,executed=0)


def fixed_ids():
    fixed=bundle.pin(BINARY)
    for binary in (SCAN,BINARY):
        symbols=subprocess.run(['/usr/bin/nm',str(binary)],capture_output=True,check=True,text=True,timeout=4).stdout
        deps=subprocess.run(['/usr/bin/readelf','-d',str(binary)],capture_output=True,check=True,text=True,timeout=4).stdout
        require(symbols and not re.search(r'\b(JS_|JS_Eval|v8__|run_realm|program_turn|run_programs|execute\b)',symbols))
        require('NEEDED' in deps and not re.search(r'(libnode|quickjs|libv8|libjavascriptcore|libmozjs|libwebkit|libsoup)',deps,re.I))
    return fixed

def verify():
    require(len(sys.argv)==1,'offline inventory only')
    fixed=fixed_ids()
    cmd=invocation(BINARY)
    scmd=invocation(SCAN)
    check(scmd,fixed[SCAN.name])
    results={}
    def sample(scripts,*sources):
        require(fixed==bundle.pin(BINARY))
        # Positive artificial scripts carry a nonce granted by every layer.
        doc=example(scripts,policy="script-src 'self' 'nonce-Qmx1ZQ==', script-src 'strict-dynamic' 'nonce-Qmx1ZQ=='")
        entries,_=plan(doc,scmd,fixed[SCAN.name])
        require(len(entries)==len(sources))
        payloads=[bundle.record(ORIGIN+validate(doc,k),body) for k,body in zip(entries,sources)]
        return bundle.final(doc,payloads)
    def observe(blob):
        require(fixed==bundle.pin(BINARY))
        r=probe(BINARY,cmd,fixed[BINARY.name],blob)
        require(fixed==bundle.pin(BINARY))
        return r
    def case(name,blob,want,bare=True,here=True,n=1):
        f=decode(observe(blob))
        require(f['bare']==bare and f['current_external']==here and f['inspected']==n and
                f['labels']=={k:[b for j,b in enumerate(BITS) if flag&(1<<j)] for k,flag in want.items()},(name,f))
        results[name]='matched'
    def single(code):return sample(INLINE*6+SCRIPT,code)
    case('direct member',single(b'const E=window.KeyboardEvent; E.prototype;'),{'KeyboardEvent':14})
    case('one alias',single(b'let A=globalThis.CSSStyleSheet; const b=A; b.prototype;'),{'CSSStyleSheet':14})
    case('computed key',single(b'var a=self["MessageChannel"];a["prototype"];'),{'MessageChannel':14})
    case('function parameter',single(b'function install(x,z){z.prototype;} install(0,window.PointerEvent);'),{'PointerEvent':14})
    case('plain',single(b'new MessagePort();NodeFilter.prototype;'),{'NodeFilter':10,'MessagePort':2})
    case('arbitrary page names',single(b'const SuperLocal=window.NoSuchThing;SuperLocal.prototype;'),{})
    case('comments and non-key strings',single(b'/*MessagePort*/"Worker"; //x.prototype\n"fetch";'),{},False)
    case('skip after step',sample(INLINE*6+SCRIPT*2,b'let a=window.WheelEvent;',b'new Worker();'),{'WheelEvent':6},False)
    sync=SCRIPT.replace(b'defer',b'')
    case('early classic',sample(sync+INLINE*6,b'let a=window.EventSource;a.prototype;'),{'EventSource':13},True,False)
    case('earlier and current',sample(sync+INLINE*5+SCRIPT,b'new KeyboardEvent();',b'new KeyboardEvent(); a.prototype;'),
         {'KeyboardEvent':3},True,True,2)
    case('not executed',single(b'throw Error(); let A=window.Storage; A.prototype;'),{'Storage':14})
    # Original fixture's first self-only policy denies all inline code.
    blocked=example(INLINE*6+SCRIPT)
    entries,_=plan(blocked,scmd,fixed[SCAN.name]);require(len(entries)==1)
    pending=bundle.final(blocked,[bundle.record(ORIGIN+validate(blocked,entries[0]),b'window.CSS;')])
    refused=observe(pending)
    require(refused[0]==4 and refused[2]==1 and refused[4]==6 and not any(refused[5:]),'policy intersection')
    results['policy intersection']='refused'
    for name,blob in [('mismatched path',single(b'let e=window.NodeFilter;').replace(b'/files/build.one.js',b'/files/build.two.js',1)),
                      ('missing source',bundle.final(example(INLINE*6+SCRIPT),[])),
                      ('insufficient dispatches',sample(INLINE*4+SCRIPT,b'window.CSS;'))]:
        value=observe(blob)
        require(value[0]!=0 and not any(value[5:]),name)
        results[name]='refused'
    require(fixed==fixed_ids())
    Path('tmp/source-inventory-controls.json').write_text(json.dumps(dict(binaries=fixed,controls=results),indent=2)+'\n')
    print('PASS',len(results),'isolated source-only controls; browser runtime symbols absent, zero executed programs.')
    return fixed,cmd,scmd

if __name__=='__main__':
    verify()
