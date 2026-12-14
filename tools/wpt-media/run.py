#!/usr/bin/python3
"""Reviewed media sample in local Window-style HTML."""
import argparse, concurrent.futures, importlib.util, json, re, subprocess, sys, tempfile
from collections import Counter
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import worker_identity

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
WORK = HERE/'.work'
DOM = HERE.parent/'wpt-dom'
spec=importlib.util.spec_from_file_location('dom',DOM/'run.py')
dom=importlib.util.module_from_spec(spec)
spec.loader.exec_module(dom)
MANIFEST=json.loads((HERE/'manifest.json').read_text())
CASES=MANIFEST['scripts']+[dict(name='project-empty-ranges',n=48)]
assert MANIFEST['revision']==dom.FULL['revision']

def fetch(src,digest):
    if not re.fullmatch(r'media-source/[\w-]+\.html|html/semantics/embedded-content/media-elements/[\w-]+\.html|resources/testharness\.js',src):
        raise ValueError(src)
    cache=WORK/Path(src).name
    if not cache.exists():
        url='https://raw.githubusercontent.com/web-platform-tests/wpt/'+MANIFEST['revision']+'/'+src
        subprocess.run(['curl','-fsS','--max-time','20',url,'-o',str(cache)],check=True)
    if dom.digest(cache)!=digest:raise ValueError('unexpected digest: '+src)
    return cache.read_bytes().decode('utf-8')

def prepare(out):
    full=fetch('resources/testharness.js',dom.FULL['harness_sha256'])
    (out/'testharness.js').write_text(full)
    predicates=[re.search(r'^    function '+n+r'\(.*?^    \}',full,re.M|re.S)[0] for n in dom.PREDICATES+(
          'assert_object_equals','assert_throws_exactly','assert_throws_exactly_impl',
          'promise_rejects_exactly','bring_promise_to_current_realm','promise_rejects_js','code_unit_str','sanitize_unpaired_surrogates')]
    adapter=(HERE.parent/'wpt-stream'/'adapter.js').read_text().replace('/* PREDICATES */','\n'.join(predicates))
    if adapter.count('unreached_func(msg) {')!=1: raise ValueError('unexpected adapter version')
    adapter=adapter.replace('unreached_func(msg) {',"""
            step_func(fn) {
                const row=this;
                return function(...args) {
                    const before=current;
                    current=row;
                    try { return fn.apply(this,args); }
                    catch(err) { row.reject(err); }
                    finally { current=before; }
                };
            },
            unreached_func(msg) {
    """)
    adapter+='\nglobalThis.done=()=>{};\n'
    if '</script' in adapter:raise ValueError('unsafe inline adapter')
    paths={}
    def page(key,html):
        paths[key]=key+'.html'
        (out/paths[key]).write_text('<!doctype html><meta charset="utf-8"><title>media</title>\n'+html)
    def pair(key,body,prefix=""):
        page('pair-'+key,prefix+'<script>'+adapter+'</script>\n<script>'+body+'\n</script>\n<script>globalThis.__adapterFinished=__finishLocal().then(()=>document.title)</script>')
    pair('control',"""
test(()=>assert_equals(NaN, NaN), 'valid');
test(()=>assert_equals(0,-0), 'signed zero');
test(()=>assert_array_equals([7],[8]), 'different arrays');
test(()=>__unknownApi(), 'absent');
test(()=>{}, 'no assertions');
test(t=>t.step_func(()=>assert_equals(2,3))(),'negative callback');
test(t=>t.step_func(()=>assert_true(true))(),'positive callback');
promise_test(async ()=>assert_equals(await Promise.resolve(3),3),'fulfilled');
promise_test(async ()=>assert_equals(await Promise.resolve(3),4),'async failure');
promise_test(t=>promise_rejects_js(t, TypeError, Promise.reject(new TypeError())), 'correct rejection');
promise_test(t=>promise_rejects_js(t, TypeError, Promise.resolve(true)), 'unexpected fulfillment');
promise_test(t=>promise_rejects_js(t, TypeError, Promise.reject(new RangeError())), 'wrong rejection');
promise_test(async ()=>__missingApi(), 'async absent');
""")
    media='<audio id="a"></audio><video id="v"></video><div id="log"></div>'
    pair('guard',"""
let currentSource;
test(()=>{currentSource=new MediaSource();assert_true(/^blob:./.test(URL.createObjectURL(currentSource)))},'valid URL');
test(()=>assert_true(MediaSource.isTypeSupported('video/webm;codecs="vp8"') ||
    MediaSource.isTypeSupported('video/mp4;codecs="avc1.4d001e"')),'some supported type');
for(const id of ['a','v']) {
    const node=document.getElementById(id);
    test(()=>assert_true(node.readyState===0 && node.HAVE_NOTHING===0),'initial ready '+id);
    test(()=>assert_true(node.networkState===0 && node.NETWORK_EMPTY===0),'initial network '+id);
}
test(()=>assert_true(Number.isNaN(currentSource.duration)), 'numeric duration');
""",media)
    def select(src,ranges):
        if not ranges:return src
        lines=src.splitlines(keepends=True)
        return ''.join(''.join(lines[lo-1:hi]) for lo,hi in ranges)
    for i,row in enumerate(CASES):
        prefix=media if row['name'] in ('network','ready','project-empty-ranges') else '<div id="log"></div>'
        if 'file' not in row:
            src=(HERE/'empty-ranges.js').read_text()
        else:
            src=fetch(row['file'],row['sha256'])
            if row['lines']:
                src=select(src,row['lines'])
            else:
                body=re.findall(r'<script>(.*?)</script>',src,re.S)
                if len(body)!=1: raise ValueError('inline source changed')
                src=body[0]
        if re.search(r'</script|fetch\s*\(|\b(?:async_test|importScripts|XMLHttpRequest|setTimeout|'
                     r'BYOB|SharedArrayBuffer|structuredClone|postMessage)\b|\{\{host',src,re.I):
            raise ValueError(row['file'])
        page(f'up-{i}',prefix+'<script src="testharness.js"></script>\n'+dom.HOOK+'\n<script>'+src+'\n</script>')
        pair(str(i),src,prefix)
    (out/'pages.json').write_text(json.dumps(paths))

def monitor(out,kind,*args):
    name='media-'+out.name+'-'+kind
    subprocess.run([sys.executable,'tests/monitor.py',name,*args],cwd=ROOT,check=True)
    record=json.loads((ROOT/'tmp'/(name+'.json')).read_text())
    if record['flags'] or not record['samples'] or record['exit_code']!=0:
        raise RuntimeError('monitor check failed: '+name)
    stats={k:record[k] for k in ('wall_seconds','child_cpu_s','max_individual_RSS_native',
        'peak_sampled_PSS_MiB','child_block_writes_MiB','artifacts_delta_MiB','flags')}
    stats.update(disk_MiB=[record[k]['disk_free_MiB'] for k in ('baseline','final')],samples=len(record['samples']))
    return stats

def capture_lilt(out,binary,jobs):
    control=dom.lilt(out,binary,'control')
    if control!=json.loads((out/'pair-control.json').read_text()) or dom.decode(control)[1]!=['P1','F1','F1','R0','P0','F1','P1','P1','F1','P1','F1','F1','R0']:
        raise ValueError('bad positive/negative controls: '+control)
    guard=dom.lilt(out,binary,'guard')
    (out/'guard.json').write_text(json.dumps(guard))
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        titles=list(pool.map(lambda i:dom.lilt(out,binary,i),range(len(CASES))))
    (out/'lilt.json').write_text(json.dumps(titles))

def grade(out,i,title):
    upstream=json.loads((out/f'up-{i}.json').read_text())
    adapted=json.loads((out/f'pair-{i}.json').read_text())
    entries=upstream['tests']
    ch,cp=dom.decode(adapted)
    lh,lp=dom.decode(title)
    if upstream['status'] or len(entries)!=CASES[i]['n'] or len(entries)!=len(cp) or ch!=dom.name_hash(entries):
        raise ValueError(('Chrome harness mismatch',i,upstream,adapted))
    if lh!=ch or len(lp)!=len(cp):lp=['U']*len(cp)
    guard=json.loads((out/'guard.json').read_text())
    check=json.loads((out/'pair-guard.json').read_text())
    gh,gp=dom.decode(guard)
    if dom.decode(check)[1]!=['P1']*7:raise ValueError('Chrome guard failed')
    if gh!=dom.decode(check)[0] or len(gp)!=7:gp=['U']*7
    result=[]
    for idx,((name,native),cs,ls) in enumerate(zip(entries,cp,lp,strict=True)):
        if native not in (0,1) or cs[0]!='PF'[native]:
            raise ValueError(('Chrome adapter differs from full harness',i,name,native,cs))
        status='unsupported'
        if ls.startswith('F'):status='fail'
        elif ls.startswith('P'):
            status='pass' if ls==cs and int(ls[1:])>0 else 'inconclusive'
        namepart=CASES[i]['name']
        # Don't credit undefined===undefined, isNaN(undefined), or a
        # constructor that always throws / support check that always says no.
        required=[]
        if namepart=='url-null':required=[0]
        if namepart=='types' and name.startswith('Test invalid'):required=[1]
        if namepart=='ready':required=[2+2*idx]
        if namepart=='network':required=[3+2*idx]
        if namepart=='closed':required=[6]
        if status=='pass' and any(gp[j]!='P1' for j in required):status='inconclusive'
        result.append(dict(file=namepart,index=idx+1,name=name,group=(name.split(' "')[0] if namepart=='types' else name.split(' ')[0] if namepart=='project-empty-ranges' else namepart),
                           chrome_original=native,chrome_adapter=cs,lilt_adapter=ls,strict=status))
    return result

def counts(rows):
    return dict(total=len(rows),chrome_original=sum(t['chrome_original']==0 for t in rows),
                chrome_positive_assertions=sum(t['chrome_adapter'].startswith('P') and t['chrome_adapter']!='P0' for t in rows),
                lilt_returned=sum(t['lilt_adapter'].startswith('P') for t in rows),
                strict=dict(Counter(t['strict'] for t in rows)))

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--binary',type=Path,default=ROOT/'build/lilt')
    p.add_argument('--jobs',type=int,default=6,choices=range(4,9))
    a=p.parse_args()
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK)); print(out,flush=True)
    binary=a.binary.resolve()
    def hashes():
        return worker_identity.checksums(binary)
    identity=hashes()
    prepare(out)
    # Await our title promise just as we await Chrome's testharness collector.
    src=(DOM/'chrome.mjs').read_text()
    if src.count("'document.title'")!=1:raise ValueError('unexpected collector version')
    driver=out/'async.mjs'
    driver.write_text(src.replace("'document.title'","'globalThis.__adapterFinished'"))
    stats={'chrome':monitor(out,'chrome','node',str(driver),out.as_uri(),str(out/'pages.json'),str(out)),
           'lilt':monitor(out,'lilt',sys.executable,__file__,'--capture',str(out),str(binary),str(a.jobs))}
    if hashes()!=identity:raise ValueError('binary changed; discard these results')
    titles=json.loads((out/'lilt.json').read_text())
    rows=[r for i,t in enumerate(titles) for r in grade(out,i,t)]
    demo=[r for r in rows if r['file']=='project-empty-ranges']
    rows=[r for r in rows if r['file']!='project-empty-ranges']
    grouped={g:counts([r for r in rows if r['group']==g]) for g in sorted(set(r['group'] for r in rows))}
    report=dict(revision=MANIFEST['revision'],js_worker=worker_identity.selected(binary).name,sha256=identity,jobs=a.jobs,chrome=(out/'version.txt').read_text(),
                controls=json.loads((out/'pair-control.json').read_text()),guard=json.loads((out/'guard.json').read_text()),overall=counts(rows),
                by_api=grouped,resources=stats,tests=rows,project=counts(demo),project_tests=demo,
                project_sha256=dom.digest(HERE/'empty-ranges.js'))
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(report['overall']);print('project',report['project'])

if __name__=='__main__':
    if len(sys.argv)==5 and sys.argv[1]=='--capture':capture_lilt(Path(sys.argv[2]),Path(sys.argv[3]),int(sys.argv[4]))
    else:main()
