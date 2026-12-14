#!/usr/bin/python3
"""Reviewed local synchronous WPT subset. No browser or harness polyfills."""
import argparse, concurrent.futures, hashlib, json, re, subprocess, tempfile, threading, time
import psutil
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import worker_identity
from collections import Counter

ROOT = Path(__file__).resolve().parent
WORK = ROOT / '.work'
FULL = json.loads((ROOT/'manifest.json').read_text())
CASES = FULL['tests']
HARNESS = re.compile(r'<script[^>]+src=["\x27]?/resources/testharness\.js[^>]*>\s*</script>', re.I)
REPORT = re.compile(r'<script[^>]+src=["\x27]?/resources/testharnessreport\.js[^>]*>\s*</script>', re.I)
HOOK = ('<script>globalThis.__reference=new Promise(resolve=>add_completion_callback('
        '(tests,status)=>resolve({status:status.status,tests:tests.map(t=>[t.name,t.status])})))</script>')
PREDICATES = ('assert', 'same_value', 'assert_true', 'assert_false', 'assert_equals', 'assert_not_equals',
              'assert_array_equals', 'assert_class_string', 'assert_unreached', 'assert_throws_js', 'assert_throws_js_impl')

def digest(f):
    return hashlib.sha256(f.read_bytes()).hexdigest()

def fetch(path, sha):
    if not re.fullmatch(r'(dom/(nodes|events|lists)/[\w.-]+\.html|resources/testharness\.js)',path):
        raise ValueError(path)
    dest = WORK / 'raw' / path
    if not dest.exists():
        dest.parent.mkdir(parents=True,exist_ok=True)
        url = 'https://raw.githubusercontent.com/web-platform-tests/wpt/'+FULL['revision']+'/'+path
        content = subprocess.check_output(['curl','-fsS','--max-time','15',url])
        if hashlib.sha256(content).hexdigest()!=sha:
            raise ValueError('Unexpected bytes '+path)
        dest.write_bytes(content)
    if digest(dest)!=sha:
        raise ValueError('Invalid SHA-256 '+path)
    return dest.read_bytes().decode('utf8')

def prepare(out):
    full = fetch('resources/testharness.js', FULL['harness_sha256'])
    functions = []
    for name in PREDICATES:
        # Copy original complete function (including any nested helpers) verbatim.
        m = re.search(r'^    function '+name+r'\(.*?^    \}',full,re.M|re.S)
        if not m:
            raise ValueError('Upstream API changed: '+name)
        functions.append(m[0])
    adapter = (ROOT/'adapter.js').read_text().replace('/* PREDICATES */','\n'.join(functions))
    if '</script' in adapter: raise ValueError('Inline script not safe')
    (out/'testharness.js').write_text(full)
    # Positive, assertion-failure, missing-API and no-check controls are
    # separate local probes, never counted as WPT cases.
    control = """<!doctype html><title>control</title><script>""" + adapter + """</script>
<script>
test(()=>assert_equals(NaN, NaN), 'equal');
test(()=>assert_equals(0, -0), 'signed zero');
test(()=>assert_array_equals([7], [8]), 'different arrays');
test(()=>assert_false(true), 'different booleans');
test(()=>__not_defined(), 'unavailable');
test(()=>{}, 'empty');
__finishLocal();
</script>"""
    (out/'pair-control.html').write_text(control)
    paths = {'pair-control':'pair-control.html'}
    for i,c in enumerate(CASES):
        src = fetch(c['path'],c['sha256'])
        assert len(HARNESS.findall(src))==len(REPORT.findall(src))==1,c
        # Chrome also runs the entire pinned, unmodified testharness.js with
        # only the output reporter replaced. Both run identical inline pages.
        native = REPORT.sub(HOOK,HARNESS.sub('<script src="testharness.js"></script>',src))
        inline = REPORT.sub('',HARNESS.sub(lambda _:'<script>'+adapter+'</script>',src))
        inline += '\n<script>__finishLocal();</script>\n'
        assert not re.search(r'<script[^>]+src=|async_test\(|promise_test\(',inline,re.I)
        for stem,body in [('up-',native),('pair-',inline)]:
            key=stem+str(i)
            paths[key]=key+'.html'
            (out/paths[key]).write_text(body)
    (out/'pages.json').write_text(json.dumps(paths))

def chrome(out):
    subprocess.run(['node',str(ROOT/'chrome.mjs'),out.as_uri(),str(out/'pages.json'),str(out)],
                   check=True,timeout=120,stderr=(out/'chrome.log').open('w'))

def lilt(out,binary,i):
    f=out/f'pair-{i}.html'
    try:
        r=subprocess.run([str(binary),'--dump','--enable-local-scripts',str(f)],capture_output=True,text=True,timeout=5)
        (out/f'dump-{i}.txt').write_text(r.stdout+'\n'+r.stderr)
        m=re.search(r'title="(DOM-[0-9a-f]+-[A-Z0-9.]+)"',r.stdout)
        if r.returncode==0 and m and re.search(r'\bscripts=[1-9]\d*\b',r.stdout):
            return m[1]
    except subprocess.TimeoutExpired:
        return 'timeout'
    return 'worker/error'

def decode(title):
    m=re.fullmatch(r'DOM-([a-f0-9]+)-([A-Z0-9.]+)',title)
    if not m: return '',[]
    return m[1],m[2].split('.')

def name_hash(tests):
    h=2166136261
    for name,status in tests:
        data=(name+'\0').encode('utf-16-le')
        for j in range(0,len(data),2):
            h=((h ^ (data[j]+256*data[j+1]))*16777619) & 0xffffffff
    return format(h,'x')

def sample(stop,usage):
    root=psutil.Process()
    start=time.monotonic()
    psutil.cpu_percent()
    while True:
        rss=0
        for proc in [root]+root.children(recursive=True):
            try:
                rss+=proc.memory_info().rss
            except psutil.Error:
                pass
        usage.append(dict(t=round(time.monotonic()-start,3),rss_KiB=rss//1024,host_cpu_pct=psutil.cpu_percent()))
        if stop.wait(1):break

def grade(out,i,output):
    up=json.loads((out/f'up-{i}.json').read_text())
    adapted=json.loads((out/f'pair-{i}.json').read_text())
    chash,chrome_rows=decode(adapted)
    lhash,lilt_rows=decode(output)
    if up['status'] or not up['tests'] or len(up['tests'])!=len(chrome_rows) or chash!=name_hash(up['tests']):
        raise ValueError(('Chrome harness mismatch', i, up, adapted))
    if chash!=lhash or len(lilt_rows)!=len(chrome_rows):
        lilt_rows=['U']*len(chrome_rows)
    tests=[]
    for (label,native),cs,ls in zip(up['tests'],chrome_rows,lilt_rows):
        if native not in (0,1) or cs[0]!='PF'[native] or int(cs[1:])==0:
            raise ValueError(('Chrome adapter disagreement or vacuous test',i,label,cs,native))
        status='unsupported'
        if ls.startswith('F'): status='fail'
        elif ls==cs and ls.startswith('P') and int(ls[1:])>0: status='pass'
        elif ls.startswith('P'): status='inconclusive'
        tests.append(dict(name=label,chrome_wpt=native,chrome_adapter=cs,lilt_adapter=ls,lilt=status))
    return dict(path=CASES[i]['path'],group=CASES[i]['group'],tests=tests,chrome_output=adapted,lilt_output=output)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--binary',type=Path,default=ROOT/'../../build/lilt')
    parser.add_argument('--jobs',type=int,default=8,choices=range(1,31))
    parser.add_argument('--report',type=Path)
    a=parser.parse_args()
    WORK.mkdir(exist_ok=True)
    out=Path(tempfile.mkdtemp(dir=WORK))
    print('Run:',out.name,flush=True)
    binary=a.binary.resolve()
    hashes=worker_identity.checksums(binary)
    prepare(out)
    usage=[]; stop=threading.Event()
    monitor=threading.Thread(target=sample,args=(stop,usage),daemon=True)
    monitor.start()
    t=time.monotonic()
    chrome(out)
    mid=time.monotonic()
    check=lilt(out,binary,'control')
    expected=json.loads((out/'pair-control.json').read_text())
    if check!=expected or decode(check)[1]!=['P1','F1','F1','F1','R0','P0']:
        raise ValueError(('Unexpected diagnostic control',check,expected))
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        titles=list(pool.map(lambda i:lilt(out,binary,i),range(len(CASES))))
    wall=time.monotonic()-mid
    stop.set(); monitor.join()
    (out/'titles.json').write_text(json.dumps(titles,indent=1))
    assert hashes==worker_identity.checksums(binary)
    files=[grade(out,i,v) for i,v in enumerate(titles)]
    stats={}
    for group in ('overall','events','tokens','attributes','selectors'):
        rows=[t for f in files if group in ('overall',f['group']) for t in f['tests']]
        stats[group]=dict(total=len(rows),chrome_pass=sum(t['chrome_wpt']==0 for t in rows),lilt=dict(Counter(t['lilt'] for t in rows)))
    report=dict(revision=FULL['revision'],js_worker=worker_identity.selected(binary).name,sha256=hashes,chrome=(out/'version.txt').read_text(),jobs=a.jobs,controls=check,
                chrome_two_pass_seconds=round(mid-t,3),lilt_seconds=round(wall,3),samples=usage,counts=stats,files=files)
    path=a.report or out/'results.json'
    path.write_text(json.dumps(report,indent=2)+'\n')
    print(stats,'durations',round(mid-t,3),round(wall,3))
if __name__=='__main__':main()
