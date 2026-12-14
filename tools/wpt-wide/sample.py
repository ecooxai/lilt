#!/usr/bin/python3
"""Pin the benign, dependency-free WPT sample before opening either browser."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import hashlib, json, re, subprocess, threading, time, urllib.parse
from pathlib import Path

ROOT=Path(__file__).resolve().parent
WORK=ROOT/'.work'
REV='9c8fd7bacaf0f7f00945ca2907a271370c275eb8'
STRATA=['CSS2/selectors','CSS2/normal-flow','CSS2/margin-padding-clear',
        'CSS2/borders','CSS2/backgrounds','CSS2/text','CSS2/fonts','css-color','css-display']
N=18
UNSAFE=re.compile(r'(?:crash|repro|fuzz|assert|exploit|security|\bcve|bug[0-9-]|hang|infinite|recursive|malicious|stack-overflow|timeout|stress|huge|gigantic|exhaust|very-large|out-of-memory|deep-nest|performance|slow-|million|pathological|billion|overflow-memory|[0-9]{6,})',re.I)
RESOURCE=re.compile(r'(?:<script|<img|<image|<iframe|<svg|<canvas|<video|<audio|<object|<embed|<applet|<form|<input|<frameset|<source|<style[^>]*src|<base\b|<math|\bon\w+\s*=|url\s*\(|@import|@font-face|ahem|@keyframes|\banimation\s*:|\btransition\s*:|rel\s*=\s*["\x27]?(?:stylesheet|preload|prefetch)|reftest-wait|http-equiv|javascript:|name\s*=\s*["\x27]?fuzzy|data:|<\?xml-stylesheet|\b(?:interact|animated|userstyle|manual|paginated|print-only|paged)\b)',re.I)
def hash_bytes(b):return hashlib.sha256(b).hexdigest()
def order(p):return hash_bytes((REV+':'+p).encode())
def curl(url):
    return subprocess.check_output(['curl','--max-time','14','-fsS',url])
def get(path):
    if not re.fullmatch(r'css/[A-Za-z0-9_./-]+',path) or '..' in path:raise ValueError(path)
    p=WORK/'cases'/path
    if not p.exists():
        p.parent.mkdir(parents=True,exist_ok=True)
        body=curl('https://raw.githubusercontent.com/web-platform-tests/wpt/'+REV+'/'+path)
        tmp=p.with_suffix('.partial'+str(threading.get_ident()))
        tmp.write_bytes(body)
        tmp.replace(p)
    return p.read_bytes()
def unsafe_source(s):
    # The WPT <meta name="assert"> field states the normative expectation.
    return UNSAFE.search(re.sub(r'name\s*=\s*["\x27]assert["\x27]', '', s, flags=re.I))
def inspect(f):
    try:
        s=get(f)
        if len(s)>16384:return 'size',None
        s=s.decode('utf8')
        if unsafe_source(s):return 'safety',None
        if RESOURCE.search(s):return 'resource',None
        refs=[r for r in re.findall(r'<link[^>]+>',s,re.I) if re.search(r'rel\s*=\s*["\x27]?(?:mis)?match',r,re.I)]
        if len(refs)!=1 or 'mismatch' in refs[0]:return 'reference',None
        href=re.search(r'href\s*=\s*["\x27]([^"\x27]+)',refs[0],re.I)
        if not href:return 'reference',None
        ref=urllib.parse.urljoin('/'+f,href[1]).lstrip('/')
        if not ref.endswith(('.xht','.html','.xhtml')) or UNSAFE.search(ref):return 'reference',None
        rs=get(ref)
        if len(rs)>16384:return 'size',None
        rs=rs.decode('utf8')
        if unsafe_source(rs):return 'safety',None
        if RESOURCE.search(rs):return 'resource',None
        if re.search(r'rel\s*=\s*["\x27]?(?:mis)?match',rs):return 'chained',None
        if s==rs:return 'identical',None
        return 'include',ref
    except (IndexError, ValueError, subprocess.SubprocessError, OSError):return 'unavailable',None
def listing(d):
    index=WORK/(d.replace('/','-')+'.txt')
    if index.exists():return index.read_text().splitlines()
    url='https://chromium.googlesource.com/external/github.com/web-platform-tests/wpt/+/'+REV+'/css/'+d+'/?format=JSON'
    return [e['name'] for e in json.loads(curl(url)[5:])['entries'] if 'ref' not in e['name'] and e['type']=='blob']
def main():
    t=time.monotonic()
    WORK.mkdir(exist_ok=True)
    exclude=set(json.loads((ROOT.parent/'wpt/manifest.json').read_text())['sha256'])
    pairs=[]; stats={}; failed=[]
    with ThreadPoolExecutor(5) as pool:
        for d in STRATA:
            names=['css/'+d+'/'+s for s in listing(d) if s.endswith(('.xht','.html','.xhtml')) and 'ref' not in s]
            ranked=sorted((x for x in names if x not in exclude and not UNSAFE.search(x)),key=order)
            counts=Counter()
            for i in range(0,min(80,len(ranked)),10):
                batch=ranked[i:i+10]
                for f,(reason,ref) in zip(batch,pool.map(inspect,batch)):
                    if counts['include']>=N:break
                    counts[reason]+=1
                    if reason=='include':pairs.append((f,ref))
                    if reason=='unavailable':failed.append(f)
                if counts['include']>=N:break
            stats[d]=dict(eligible_names=len(ranked),excluded_names=len(names)-len(ranked),**counts)
            print(d,counts['include'],counts['unavailable'],round(time.monotonic()-t,1),flush=True)
    manifest=dict(revision=REV,selection=stats,unavailable=failed,pairs=pairs,
                  sha256={p:hash_bytes(get(p)) for pair in pairs for p in pair})
    (WORK/'candidate.json').write_text(json.dumps(manifest,indent=2)+'\n')
    print('total',len(pairs),flush=True)
if __name__=='__main__':main()
