#!/usr/bin/python3
"""Reviewed CSSOM View and media query sample in local Window-style HTML."""
import os, argparse, concurrent.futures, importlib.util, json, re, subprocess, sys, tempfile
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0,str(HERE.parent))
import worker_identity
WORK = HERE/'.work'
DOM = HERE.parent/'wpt-dom'
spec=importlib.util.spec_from_file_location('dom',DOM/'run.py')
dom=importlib.util.module_from_spec(spec)
spec.loader.exec_module(dom)
MANIFEST=json.loads((HERE/'manifest.json').read_text())
CASES=MANIFEST['scripts']
assert MANIFEST['revision']==dom.FULL['revision']

def fetch(src,digest):
    if not re.fullmatch(r'css/(?:cssom-view|mediaqueries)/[\w.-]+\.html|resources/testharness\.js',src):
        raise ValueError(src)
    cache=WORK/Path(src).name
    if not cache.exists():
        url='https://raw.githubusercontent.com/web-platform-tests/wpt/'+MANIFEST['revision']+'/'+src
        subprocess.run(['curl','-fsS','--max-time','20',url,'-o',str(cache)],check=True)
    if dom.digest(cache)!=digest:raise ValueError('unexpected digest: '+src)
    return cache.read_bytes().decode('utf-8')

def test_sources(out):
    full=fetch('resources/testharness.js',dom.FULL['harness_sha256'])
    (out/'testharness.js').write_text(full)
    predicates=[re.search(r'^    function '+n+r'\(.*?^    \}',full,re.M|re.S)[0] for n in dom.PREDICATES+(
          'assert_throws_dom','assert_throws_dom_impl','assert_readonly','assert_object_equals','assert_throws_exactly','assert_throws_exactly_impl',
          'promise_rejects_exactly','bring_promise_to_current_realm','promise_rejects_js','code_unit_str','sanitize_unpaired_surrogates')]
    adapter=(HERE.parent/'wpt-mutation'/'adapter.js').read_text().replace('/* PREDICATES */','\n'.join(predicates))
    adapter=adapter.replace('for (const predicate of [assert_true,','for (const predicate of [assert_throws_dom, assert_readonly, assert_class_string, assert_true,')
    if '</script' in adapter:raise ValueError('unsafe inline adapter')
    return adapter

def prepare(out):
    adapter=test_sources(out)
    paths={}
    def page(key,html):
        paths[key]=key+'.html'
        (out/paths[key]).write_text('<!doctype html><meta charset="utf-8"><title>queries</title>\n'+html)
    def pair(key,body):
        page('pair-'+key,'<body><script>'+adapter+'</script>\n<script>'+body+'\n</script>\n<script>globalThis.__adapterFinished=__finishLocal().then(()=>document.title)</script>')
    pair('control',"""
test(()=>assert_equals(NaN, NaN), 'valid');
test(()=>assert_equals(0,-0), 'signed zero');
test(()=>assert_array_equals([7],[8]), 'different arrays');
test(()=>__unknownApi(), 'absent');
test(()=>{}, 'no assertions');
let positive=async_test('positive'); Promise.resolve(1).then(positive.step_func_done(v=>assert_equals(v,1)));
let negative=async_test('negative'); Promise.resolve(1).then(negative.step_func_done(v=>assert_equals(v,2)));
""")
    pair('guard',"""
test(()=>assert_true(window.matchMedia("all").matches===true&&window.matchMedia("not all").matches===false),'true and false');
test(()=>assert_true(window.matchMedia("   all ").media==="all"&&window.matchMedia("::").media==="not all"),'serialization not echo');
test(()=>assert_true(window.matchMedia("(min-width: 799px)").matches&&!window.matchMedia("(min-width: 801px)").matches),'width signs');
test(()=>assert_true(window.innerWidth===800&&window.innerHeight===600&&window.devicePixelRatio===1),'metrics');
test(()=>assert_true(typeof matchMedia("screen").matches==="boolean"&&matchMedia("screen")!==matchMedia("screen")),'types and identity');
""")
    def select(src,ranges):
        if not ranges:return src
        lines=src.splitlines(keepends=True)
        return ''.join(''.join(lines[lo-1:hi]) for lo,hi in ranges)
    for i,row in enumerate(CASES):
        src=(HERE/'local.html').read_text() if row['name']=='project' else select(fetch(row['file'],row['sha256']),row['lines'])
        if len(dom.HARNESS.findall(src))!=1 or len(dom.REPORT.findall(src))!=1:raise ValueError(row)
        native=dom.REPORT.sub(dom.HOOK,dom.HARNESS.sub('<script src="testharness.js"></script>',src))
        adapted=dom.REPORT.sub('',dom.HARNESS.sub(lambda _:'<script>'+adapter+'</script>',src))
        adapted+='\n<script>globalThis.__adapterFinished=__finishLocal().then(()=>document.title)</script>'
        if re.search(r'<script[^>]*src=|fetch\s*\(|\b(?:async_test|promise_test|iframe|importScripts|XMLHttpRequest|setTimeout|'
                     r'step_timeout|SharedArrayBuffer|structuredClone|postMessage)\b|\{\{host',dom.HARNESS.sub('',dom.REPORT.sub('',src)),re.I):
            raise ValueError(row['file'])
        for prefix,body in [('up-',native),('pair-',adapted)]:
            key=prefix+str(i)
            paths[key]=key+'.html'
            (out/paths[key]).write_text(body)
    (out/'pages.json').write_text(json.dumps(paths))

def monitor(out,kind,*args):
    name='view-'+out.name+'-'+kind
    subprocess.run([sys.executable,'tests/monitor.py',name,*args],cwd=ROOT,check=True)
    record=json.loads((ROOT/'tmp'/(name+'.json')).read_text())
    if record['flags'] or not record['samples'] or record['exit_code']!=0:
        raise RuntimeError('monitor check failed: '+name)
    stats={k:record[k] for k in ('wall_seconds','child_cpu_s','max_individual_RSS_native',
        'peak_sampled_PSS_MiB','child_block_writes_MiB','artifacts_delta_MiB','flags')}
    stats.update(disk_MiB=[record[k]['disk_free_MiB'] for k in ('baseline','final')],samples=len(record['samples']))
    return stats

def lilt(out,binary,i):
    f=out/f'pair-{i}.html'
    try:
        r=subprocess.run([str(binary),'--dump','--width','800','--height','600','--enable-local-scripts',str(f)],capture_output=True,text=True,timeout=5)
        (out/f'dump-{i}.txt').write_text(r.stdout+'\n'+r.stderr)
        m=re.search(r'title="(DOM-[0-9a-f]+-[A-Z0-9.]+)"',r.stdout)
        if r.returncode==0 and m and re.search(r'\bscripts=[1-9]\d*\b',r.stdout):
            return m[1]
    except subprocess.TimeoutExpired:
        return 'timeout'
    return 'worker/error'

def capture_lilt(out,binary,jobs):
    expected=(out/'expected.txt').read_text()
    actual=worker_identity.selected(binary)
    if actual.name!=expected:raise RuntimeError('wrong JS engine')
    (out/'identity.json').write_text(json.dumps({actual.name:dom.digest(actual)}))
    control=lilt(out,binary,'control')
    if control!=json.loads((out/'pair-control.json').read_text()) or dom.decode(control)[1]!=['P1','F1','F1','R0','P0','P1','F1']:
        raise ValueError('bad positive/negative controls: '+control)
    guard=lilt(out,binary,'guard')
    (out/'guard.json').write_text(json.dumps(guard))
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        titles=list(pool.map(lambda i:lilt(out,binary,i),range(len(CASES))))
    if worker_identity.selected(binary)!=actual:raise RuntimeError('changed engine')
    engine='v8' if expected=='lilt-js-v8' else 'quickjs'
    for key in ['control','guard',*range(len(CASES))]:
        path=out/f'dump-{key}.txt'
        if not path.exists():continue
        output=path.read_text()
        if not re.search(r'\bjs_engine='+engine+r'\b',output):
            raise ValueError(('worker not established',key))
        if not re.search(r'\btruncated=0 .*?\berrors=0\b',output):
            if isinstance(key,int):titles[key]='worker/error'
            else:raise ValueError(('control script error',key))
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
    if dom.decode(check)[1]!=['P1']*5:raise ValueError('Chrome guard failed')
    if gh!=dom.decode(check)[0] or len(gp)!=5:gp=['U']*5
    result=[]
    for idx,((name,native),cs,ls) in enumerate(zip(entries,cp,lp,strict=True)):
        if native not in (0,1) or cs[0]!='PF'[native]:
            raise ValueError(('Chrome adapter differs from full harness',i,name,native,cs))
        status='unsupported'
        if ls.startswith('F'):status='fail'
        elif ls.startswith('P'):
            status='pass' if ls==cs and int(ls[1:])>0 else 'inconclusive'
        namepart=CASES[i]['name']
        # Same-input echo is not proof of a parser. Require independent
        # successful serialization of both whitespace and malformed queries.
        required=[]
        if namepart=='parse' and idx+1 in MANIFEST['serialization_unchanged']:required=[1]
        if namepart=='motion':required=[0]
        if namepart=='matchMedia' and idx==3:required=[2]
        if status=='pass' and any(gp[j]!='P1' for j in required):status='inconclusive'
        result.append(dict(file=namepart,index=idx+1,name=name,group=namepart,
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
    p.add_argument('--jobs',type=int,default=4,choices=range(1,5))
    p.add_argument('--engine',choices=['v8','quickjs'],default='v8')
    a=p.parse_args()
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK)); print(out,flush=True)
    binary=a.binary.resolve()
    def hashes():
        return {f.name:dom.digest(f) for f in [binary]+[binary.with_name(n) for n in
                 ['lilt-js','lilt-js-v8','lilt-js-v8.required','lilt-markup','lilt-raster']]}
    identity=hashes()
    config=out/'private-config'
    (config/'lilt').mkdir(parents=True)
    (config/'lilt/js-engine').write_text(a.engine)
    (out/'expected.txt').write_text('lilt-js-v8' if a.engine=='v8' else 'lilt-js')
    os.environ['XDG_CONFIG_HOME']=str(config)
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
    official=[r for r in rows if r['group']!='project']
    grouped={g:counts([r for r in rows if r['group']==g]) for g in sorted(set(r['group'] for r in rows))}
    report=dict(revision=MANIFEST['revision'],sha256=identity,js_worker=json.loads((out/"identity.json").read_text()),jobs=a.jobs,chrome=(out/'version.txt').read_text(),
                controls=json.loads((out/'pair-control.json').read_text()),guard=json.loads((out/'guard.json').read_text()),overall=counts(official),local_sha256=dom.digest(HERE/'local.html'),
                by_api=grouped,resources=stats,tests=rows)
    report['cohorts']={label:counts([r for r in rows if r['group'] in names]) for label,names in {
        'CSSOM view':['matchMedia','MediaQueryListEvent','dispatch','interop','legacy'],
        'Media query serialization':['parse','aspect'],
        'Feature booleans':['scheme','motion','scripting'],
        'Project controls':['project']}.items()}
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(report['overall'],grouped)

if __name__=='__main__':
    if len(sys.argv)==5 and sys.argv[1]=='--capture':capture_lilt(Path(sys.argv[2]),Path(sys.argv[3]),int(sys.argv[4]))
    else:main()
