#!/usr/bin/python3
"""Diff primary and candidate results. No cross-engine tolerance changes."""
from flex import ROOT, WORK, audit, run
from PIL import Image, ImageDraw, ImageFont
from collections import Counter
from pathlib import Path
import argparse, json

def main():
    p=argparse.ArgumentParser()
    p.add_argument('chrome')
    p.add_argument('before')
    p.add_argument('after')
    a=p.parse_args()
    data=[audit.load(d) for d in (a.chrome,a.before,a.after)]
    runs=[r for r,_ in data]
    c,b,n=runs
    assert c['engine']=='chrome' and b['engine']==n['engine']=='lilt'
    assert c['revision']==b['revision']==n['revision']
    assert [row['test'] for row in c['results']]==[pair[0] for pair in json.loads((ROOT/'manifest.json').read_text())['pairs']]
    collages=[]
    counters=[Counter() for _ in runs]
    records=[]
    visual=0
    for i,rows in enumerate(zip(*(r['results'] for r in runs),strict=True)):
        assert all(r['test']==rows[0]['test'] and r['reference']==rows[0]['reference'] for r in rows)
        path=rows[0]['test']
        record=dict(index=i,test=path,reference=rows[0]['reference'])
        records.append(record)
        photos=[load(path) for _,load in data]
        for j,(key,r) in enumerate(zip(('chrome','before','after'),rows)):
            stats=counters[j]
            status=r['status']
            stats[status]+=1
            if r.get('different_pixels')==0:stats['raw_equal']+=1
            cross=run.compare(photos[0],photos[j]) if j else 0
            record[key]=dict(status=status,ref_diff=r.get('different_pixels'),chrome_test_diff=cross)
            if rows[0]['status']=='MATCH' and status=='MATCH':
                stats['common']+=1
                if not cross:stats['common_exact']+=1
        # Audit every apparent match that isn't also Chrome-exact, plus any lost pass.
        if not any(r['status']=='MATCH' for r in rows[1:]):continue
        if all(record[k]['chrome_test_diff']==0 for k in ('before','after')):continue
        if visual%16==0:collages.append(Image.new('RGB',(2*876,8*243),'#dce1e6'))
        q=collages[-1]
        x=visual%2*876
        y=visual%16//2*243
        label=f"{i:02} {Path(path).name}   "+' / '.join(r['status'] for r in rows)
        ImageDraw.Draw(q).text((x+2,y+2),label,fill='#192438',font=ImageFont.load_default(14))
        for j,img in enumerate(photos):
            q.paste(img.convert('RGB').resize((286,215)),(x+j*291,y+20))
        visual+=1
    for i,sheet in enumerate(collages):sheet.save(WORK/f'compare{i}.png')
    results=dict(revision=c['revision'],runs=[dict(version=r['version'],jobs=r['jobs'],capture_s=r['elapsed_s'],counts=dict(counts)) for r,counts in zip(runs,counters)],rows=records)
    (WORK/'review.json').write_text(json.dumps(results,indent=2)+'\n')
    print(results['runs'])
    print('gained',[x['index'] for x in records if x['before']['status']!='MATCH' and x['after']['status']=='MATCH'])
    print('lost',[x['index'] for x in records if x['before']['status']=='MATCH' and x['after']['status']!='MATCH'])
    print(len(collages),'contact sheets')
if __name__=='__main__':main()
