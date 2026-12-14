"""Inspect real Lilt Cairo PNGs for fixed local WebGPU fixtures. Not WPT."""
from pathlib import Path
from PIL import Image
import hashlib,json,os,re,subprocess,time,sys
if sys.argv[1:] not in ([],["--v8"]):raise SystemExit("usage: verify.py [--v8]")
v8=bool(sys.argv[1:])
ROOT=Path('tmp/webgpu');ROOT.mkdir(parents=True,exist_ok=True)
results=[]
for selected,mode in [('none','none'),('cpu','lavapipe'),('hardware','vulkan')]:
    for case in range(3):
        output=ROOT/f'{mode}-{case}.png'
        if output.exists():output.unlink()
        start=time.monotonic()
        p=subprocess.run(['build/lilt-webgpu',selected,str(case),*sys.argv[1:]],text=True,capture_output=True,timeout=10,
              env={'PATH':'/usr/bin:/bin','LANG':'C.UTF-8','HOME':str(ROOT.resolve()),'NO_AT_BRIDGE':'1'})
        if p.returncode:raise RuntimeError((selected,case,p.returncode,p.stdout[-150:],p.stderr[-330:]))
        fields=dict(re.findall(r'(\w+)=([^ ]+)',p.stdout.strip()))
        if fields['mode']!=mode or int(fields['case'])!=case:raise RuntimeError(p.stdout)
        im=Image.open(output).convert('RGB')
        x,y=[float(fields[k]) for k in ('x','y')]
        if not x.is_integer() or not y.is_integer() or not (0<=x<=48 and 0<=y<=162):raise RuntimeError(p.stdout)
        x,y=int(x),int(y)
        if im.size!=(368,342):raise RuntimeError(im.size)
        inner=im.crop((x,y,x+320,y+180));colors=inner.getcolors(57601)
        def check(ok,why):
            if not ok:raise RuntimeError((selected,case,why,p.stdout,sorted(colors,reverse=True)[:4]))
        if selected=='none':
            check(colors==[(57600,(23,34,55))] and fields['frame']=='0','unavailable adapter still painted')
            count=0
        elif case==1:
            check(len(colors)==1 and colors[0][1] in [(127,0,0),(128,0,0)],'attachment clear')
            count=57600
        else:
            check(fields['frame']=='1' and fields['vertices']=='3','missing submission')
            count=sum(n for n,color in colors if color!=(0,0,0))
            check(16020<=count<=16380,'triangle area')
            if case==0:
                check(len(colors)>11000,'missing smooth interpolation')
                for j,point in enumerate(((64,140),(256,140),(160,46))):
                    px=inner.getpixel(point)
                    check(px[j]>=195 and 252<=sum(px)<=258,('gradient',j,px))
            else:
                check(fields['title']=='validated:38' and (count,(0,255,0)) in colors,'validation result')
        row=dict(mode=mode,case=case,title=fields['title'],paint_origin=[x,y],width=320,height=180,
                 checked_pixels=57600,affected_pixels=count,unique_colors=len(colors),
                 elapsed=round(time.monotonic()-start,3),sha256=hashlib.sha256(output.read_bytes()).hexdigest())
        results.append(row);print(mode,case,fields['title'],count,len(colors),row['elapsed'],flush=True)
(ROOT/('pixels-v8.json' if v8 else 'pixels.json')).write_text(json.dumps(results,indent=2)+'\n')
print('PASS 9/9 local WebGPU fixture frames, 518400 inspected panel pixels; synthetic-only, not full WebGPU or FPS')
