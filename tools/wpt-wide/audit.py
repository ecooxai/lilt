#!/usr/bin/python3
"""Static WPT cross-check. No acceptance tolerances change reftest pixels."""
from run import WORK,ROOT,read,compare
import json
from collections import Counter
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import sys
def load(p):
    out=Path(p)
    data=json.loads((out/'results.json').read_text())
    keys=json.loads((out/'keys.json').read_text())
    return data,lambda path:read(out,keys[path])
def main():
    c,chrome=load(sys.argv[1])
    l,lilt=load(sys.argv[2])
    assert c['revision']==l['revision'] and c['engine']=='chrome' and l['engine']=='lilt'
    rows=[]
    sheets=[]
    for i,(x,y) in enumerate(zip(c['results'],l['results'],strict=True)):
        assert x['test']==y['test'] and x['reference']==y['reference']
        row={'index':i,'test':x['test'],'chrome':x['status'],'lilt':y['status']}
        rows.append(row)
        if y['status']!='MATCH' or x['status']!='MATCH':continue
        a,b=chrome(x['test']),lilt(x['test'])
        row['cross_engine_diff']=compare(a,b)
        j=sum(1 for r in rows if 'cross_engine_diff' in r)-1
        if j%30==0:sheets.append(Image.new('RGB',(3*570,10*230),(222,225,230)))
        page=sheets[-1]
        left=(j%3)*570;top=(j%30//3)*230
        ImageDraw.Draw(page).text((left+1,top+1),f"{i}: {Path(x['test']).stem}",fill='#172031',font=ImageFont.load_default(13))
        for dx,img in [(0,a),(284,b)]:
            page.paste(img.convert('RGB').resize((280,210)),(left+dx,top+17))
    for i,page in enumerate(sheets):page.save(WORK/f'sheet{i}.png')
    (WORK/'audit.json').write_text(json.dumps({'chrome':c['version'],'lilt':l['version'],'rows':rows},indent=2)+'\n')
    print(c['counts'],l['counts'], 'statuses',Counter((r['chrome'],r['lilt']) for r in rows))
    print('joint',sum(1 for x in rows if 'cross_engine_diff' in x),'identical across engines',sum(1 for x in rows if x.get('cross_engine_diff')==0),'sheets',len(sheets))
if __name__=='__main__':main()
