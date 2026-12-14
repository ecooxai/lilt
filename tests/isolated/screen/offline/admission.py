#!/usr/bin/python3
"""Generated, reserved-origin bundles. No public page, credentials, display or JS."""
from pathlib import Path
import json,os,subprocess
from readback import state_payload,page
import verify as v
from display import host,require,sha
from box import invocation,probe,iso,admission_fields

binary=Path('build/isolated/screen/lilt-admission').resolve()
clean=Path('build/isolated/clean').resolve()
DECISION=['early','parse','truncated','incomplete_policy','origin','base','mime','base_policy',
          'meta_policy','document_policy','slots','state','catalog','scripts','wire','supported','layout']
PAINT=['not-reached','supported','uncovered','text-limit','failed']
GROUP=['data','unsupported','module','empty','policy','url','catalog','inline']

def inputs():
    parcel,_,_=state_payload()
    yield 'state-map',parcel,dict(allowed=2,data=3)
    inline=v.JS
    src=v.ORIGIN+'/assets/demo.js'
    def body(content,assets=(),**kwargs):
        return v.packet(page('div{width:300px}',content),assets,**kwargs)
    def script(content):
        return '<script '+inline+'>'+content+'</script>'
    data='<script type="application/json">{"tide":"high"}</script>'
    permitted=script('document.title="OK"')
    empty=script('')
    mixed='<script type="text/unknown">x</script><script type="module">export default 7</script>'
    blocked='<script>document.title="NO"</script>'
    outside='<script '+inline+' src="/assets/a.js?x"></script>'
    link='<script '+inline+' src="/assets/demo.js"></script>'
    reference=[(src,v.TLS,'throw Error("not dispatched")')]
    # Active mode refuses an unhandled single script. This image cannot
    # run that script; the expected outcome is static eligibility only.
    yield 'would-throw',body(link,reference),dict(allowed=1)
    yield 'flow',body('<div>Καλημέρα • مرحبا</div>'),{}
    yield 'data',body(data),dict(data=1)
    yield 'empty',body(empty),dict(decision='scripts',empty=1)
    yield 'module-and-other',body(mixed),dict(decision='scripts',module=1,unsupported=1)
    yield 'nonce',body(blocked),dict(decision='scripts',policy=1)
    yield 'layers',body(permitted,policy=v.CSP+", script-src 'none'"),dict(decision='scripts',policy=1)
    yield 'address',body(outside),dict(decision='scripts',url=1)
    yield 'inline-integrity',body('<script '+inline+' integrity="unused">42</script>'),dict(decision='scripts',inline=1)
    yield 'missing',body(link),dict(decision='scripts',missing=1)
    yield 'extra',body(data,reference),dict(decision='catalog',data=1)
    yield 'altered',body(link.replace(' src=',f' integrity="{v.integrity("different")}" src='),reference),dict(decision='catalog',catalog=1)
    yield 'mixed',body(data+empty+permitted+blocked+mixed+outside),dict(
        decision='scripts',data=1,empty=1,allowed=1,policy=1,module=1,unsupported=1,url=1)
    yield 'slots',body(data*97),dict(decision='slots',data=96)
    yield 'state-external',body('<script type="application/json" src="/feed.js"></script>'),dict(decision='state')
    yield 'nodes',body('<div>A</div>'*260+permitted),dict(decision='wire',allowed=1)
    yield 'glyph',body('<div>山</div>'),dict(decision='layout',paint='uncovered')
    yield 'text-limit',body('<div>'+'a'*8193+'</div>'),dict(decision='layout',paint='text-limit')
    yield 'independent',body(blocked+'<div>山</div>'),dict(decision='scripts',policy=1,paint='uncovered')
    yield 'document-csp',body('<div>x</div>',policy="default-src 'none'"),dict(decision='document_policy',paint='not-reached')
    yield 'wrong-label',body(data,page='https://second.invalid/manual'),dict(
        decision='early',paint='not-reached',status=2)
    yield 'length',body(data)+b'!',dict(decision='early',paint='not-reached',status=1)

def startup():
    require('DISPLAY' not in os.environ and 'WAYLAND_DISPLAY' not in os.environ,'display present')
    symbols=subprocess.run(['/usr/bin/nm','--format=posix',str(binary)],capture_output=True,text=True,
                           check=True,timeout=3).stdout.splitlines()
    names={row.split()[0] for row in symbols if row.strip()}
    require({'observe_transcript','render','embedded_text_fault'}<=names,'missing shared parser/render path')
    require(not any(name.startswith(('JS_','JSB_','quickjs_','v8_','soup_','gtk_','avcodec_')) or
                    name in ('run_realm','request','load_resources') for name in names),'unexpected linked path')
    return [iso.executable_id(p) for p in (binary,clean)]

def main():
    start=host.now()
    digests=startup()
    cmd=invocation(binary)
    rows=[]
    for name,packet,expect in inputs():
        require(digests==[iso.executable_id(p) for p in (binary,clean)],'identity changed')
        result=probe(binary,cmd,digests[0],packet)
        status,total,allowed,missing,denied,faults,why,executed,_,_,mutations,videos,links,paint,nodes,*counts=result
        actual=dict(allowed=allowed,missing=missing,decision=DECISION[why],paint=PAINT[paint],
                    status=status,**dict(zip(GROUP,counts)))
        expected={key:0 for key in ('allowed','missing',*GROUP)}
        expected.update(decision='supported',paint='supported')
        expected.update(expect)
        if 'status' not in expect:expected['status']=3 if expected['decision']=='document_policy' else 4 if expect.get('decision') else 0
        require(actual==expected,(name,actual,expected))
        require(total==allowed+missing+denied and not any((executed,faults,mutations,videos,links)),'execution fields')
        rows.append(dict(name=name,input_sha256=sha(packet),summary=actual,wire_nodes=nodes,
                         script_attempts=executed,denied=denied))
        print(name,DECISION[why],PAINT[paint],total,allowed,denied,flush=True)
    # Guard the fixed result grammar independent of page data.
    reference=[iso.DONE]+[0]*23
    reference[7]=15;reference[14]=1
    admission_fields(reference)
    fields=[(1,4),(3,2),(6,1),(7,0),(8,1),(11,1),(14,4),(15,2),(16,97),(17,1)]
    for pos,value in fields:
        change=list(reference);change[pos]=value
        try:admission_fields(change)
        except (AssertionError,RuntimeError,ValueError):continue
        raise RuntimeError('invalid summary accepted')
    require(startup()==digests,'binary changed')
    proof=dict(start=start,ended=host.now(),rows=rows,guards=len(fields),
               binary=digests[0],launcher=digests[1],scope='Static preflight only. Synthetic reserved origin. No session, JS, HTTP or viewer.')
    Path('tmp/admission92.json').write_text(json.dumps(proof,indent=2)+'\n')
    print('PASS',len(rows),'private preflight records and',len(fields),'aggregate checks; zero JS, no viewer')
if __name__=='__main__':main()
