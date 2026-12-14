#!/usr/bin/python3
"""Distinct, pinned Flexbox reftests with the same static comparison rules."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json, re, sys, time

ROOT = Path(__file__).resolve().parent
WORK = ROOT / '.work'
WIDE = ROOT.parent / 'wpt-wide'

# Reuse the unmodified sampler predicates, capture driver and review pipeline.
# Redirect *only* this process's manifest/cache to the independent cohort.
sys.path.insert(0, str(WIDE))
import sample
sample.ROOT, sample.WORK = ROOT, WORK
import run
import audit

def select():
    WORK.mkdir(exist_ok=True)
    prior=set()
    for directory in (ROOT.parent/'wpt', WIDE):
        prior.update(json.loads((directory/'manifest.json').read_text())['sha256'])
    names=['css/css-flexbox/'+x for x in sample.listing('css-flexbox')
           if 'ref' not in x and x.endswith(('.html','.xht','.xhtml'))]
    omit=re.compile(r'c[r]?bug|regression|testharness|scroll-timeline|manual|slow|dynamic|animation|transition|tentative|counter-style|hang|perf|stress|(?:^|-)oom', re.I)
    ranked=sorted((p for p in names if p not in prior and not sample.UNSAFE.search(p)
                   and not omit.search(p)),key=sample.order)
    counters=Counter()
    decisions={}
    pairs=[]
    start=time.monotonic()
    with ThreadPoolExecutor(5) as pool:
        for i in range(0,min(400,len(ranked)),10):
            batch=ranked[i:i+10]
            for f,(reason,ref) in zip(batch,pool.map(sample.inspect,batch)):
                if len(pairs)==100:break
                if reason=='include':
                    bodies=[sample.get(p).decode('utf8') for p in (f,ref)]
                    if any(re.search(r'(?i)(?:<\s*(?:script|frame|picture|link[^>]+as\s*=|textarea|select|button|canvas|video|object|portal|audio)\b|crbug\b|security|vulnerability|regression test for (?:https?://)?(?:bug|crbug)|text/javascript|@import\b)',s) for s in bodies):
                        reason='extra-source-filter'
                if reason=='include':pairs.append([f,ref])
                counters[reason]+=1
                decisions[f]=reason
            print(i+len(batch),len(pairs),round(time.monotonic()-start,2),flush=True)
            if len(pairs)>=100:break
    hashes={p:sample.hash_bytes(sample.get(p)) for pair in pairs for p in pair}
    manifest=dict(revision=sample.REV,population=len(names),ranked=len(ranked),
                  counters=dict(counters),decisions=decisions,pairs=pairs,sha256=hashes)
    (WORK/'candidate.json').write_text(json.dumps(manifest,indent=2)+'\n')
    print(len(pairs),len(hashes),counters)

if __name__=='__main__':
    if len(sys.argv)==2 and sys.argv[1]=='select': select()
    elif len(sys.argv)>1 and sys.argv[1]=='audit':
        sys.argv.pop(1)
        audit.main()
    else:run.main()
