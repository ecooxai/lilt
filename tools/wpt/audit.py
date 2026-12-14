#!/usr/bin/python3
"""Extra audit, not part of WPT: flag missing reference colors and red artifacts."""
from pathlib import Path
import json, sys
from PIL import Image

def read(out):
    d=Path(out)
    data=json.loads((d/'results.json').read_text())
    keys={v:k for k,v in json.loads((d/'input.json').read_text()).items()}
    def get(path):
        return Image.open(d/(keys[path]+'.png')).convert('RGB')
    return data,get

def colors(img):
    return {c:n for n,c in img.getcolors(480000)}

def audit(test, expected):
    a=colors(test)
    b=colors(expected)
    issues=[]
    if a.get((255,0,0),0)>5 and not b.get((255,0,0),0):
        issues.append('unexpected red')
    for c,n in b.items():
        if max(c)-min(c)<64 or n<5:continue
        if c not in a and n>=32: issues.append(f'missing {c} ({n})')
        if n>=512 and c in a and not .75*n<=a[c]<=1.25*n: issues.append(f'{c}: {a[c]} vs {n} pixels')
    if 480000-a.get((255,255,255),0)<.5*(480000-b.get((255,255,255),0)):
        issues.append('less than half reference ink')
    return issues

if __name__=='__main__':
    cr,chrome=read(sys.argv[1])
    li,lilt=read(sys.argv[2])
    assert cr['revision']==li['revision'] and cr['transport']==li['transport']
    assert cr['engine']=='chrome' and li['engine']=='lilt'
    for c,r in zip(cr['result'],li['result'],strict=True):
        assert c['test']==r['test'] and c['reference']==r['reference']
        if r['status']!='MATCH' or c['status']!='MATCH':continue
        flags=audit(lilt(r['test']),chrome(r['reference']))
        if flags:print(Path(r['test']).stem,', '.join(flags[:4]))

