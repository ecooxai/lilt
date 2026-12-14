"""Archive only deterministic synthetic component-player captures."""
from pathlib import Path
from datetime import datetime, timezone, timedelta
from hashlib import sha256
import json, re, shutil, sys
from PIL import Image

def require(test):
    if not test:
        raise ValueError("component capture integrity check failed")

stage=sys.argv[1]
monitor=json.loads(Path('tmp',stage+'-scale.json').read_text())
require(not monitor['flags'] and monitor['exit_code']==0)
log=Path('tmp',stage+'-scale.out').read_text()
require('Custom player: one upgrade and mount, observed state, two connections, one detach, one controller' in log)
require('Private HTTPS GTK: 27 requests, 16 media parts, 13 states, 5 frames, 2 origins' in log)
inv=re.search(r"^Private synthetic page: (\d+) nodes, 40 inline, 7 external, 1421920 inline bytes verified$",log,re.M)
require(inv and 180<=int(inv.group(1))<=230)
records=re.search(r"^Synthetic bootstrap: 40 inline, 1421920 bytes, 859508 max body, (\d+) JSON records, 7 SRI sources$",log,re.M)
require(records)
require('Shadow player: scoped screen, assigned light control, composed readiness and frame projection' in log)
inventory=dict(parsed_nodes=int(inv.group(1)),inline_count=40,inline_bytes=1421920,largest_inline=859508,static_external=7,dynamic_external=1,records=int(records.group(1)))
captures=re.findall(r"^Component PNG tmp/component-(ready|red|blue)\.png wall=(\d+) pts=(\d+)$",log,re.M)
require([x[0] for x in captures]==['ready','red','blue'])
require(int(captures[0][2])==0 and int(captures[1][2])>200000 and int(captures[2][2])-int(captures[1][2])>750000)
base=datetime.fromisoformat('2026-12-14T09:02:07+00:00')
stamp=lambda n: datetime.fromtimestamp(int(n)//1000000,tz=timezone.utc).replace(microsecond=int(n)%1000000)
frames=[]
for key,us,pts in captures:
    p=Path('tmp',f'component-{key}.png')
    when=stamp(us)
    require(abs(int(us)-p.stat().st_mtime_ns//1000)<500000)
    with Image.open(p) as src:
        require(src.format=='PNG' and 300<src.width<=1280 and 200<src.height<=900)
        img=src.convert('RGB')
    colors=img.getcolors(maxcolors=img.width*img.height)
    red=sum(n for n,(r,g,b) in colors if r>200 and g<30 and b<30)
    blue=sum(n for n,(r,g,b) in colors if b>200 and g<30 and r<30)
    print(key, img.size, pts, red,blue,when.isoformat())
    if key=='red':require(red>50000 and blue<5000)
    if key=='blue':require(blue>50000 and red<5000)
    if key=='ready':require(max(red,blue)<5000)
    frames.append(dict(file=p.name,sha256=sha256(p.read_bytes()).hexdigest(),
        captured_utc=when.isoformat(),pacific=when.astimezone(timezone(-timedelta(hours=8))).isoformat(),
        elapsed_seconds=round((when-base).total_seconds(),6),playhead_us=int(pts),
        size=img.size,red_pixels=red,blue_pixels=blue))
require(len({x['sha256'] for x in frames})==3)
binaries={f:sha256(Path('build',f).read_bytes()).hexdigest() for f in ('lilt','lilt-js','trial-gtk','lilt-js-trial')}
doc={'title':'Private GTK component player, synthetic inventory','source':'Lilt C test build. Synthetic HTTPS WebM player, 40 inline sources (1,421,920 bytes), seven SRI sources plus dynamically loaded controller, generated JSON catalog, custom element, shadow root, named slot and a composed event. Captured one test window on isolated Xvfb; dummy audio. Not YouTube or production network execution.',
     'synthetic_inventory':inventory,'test':'tests/trial_gtk.py --scale','cli_and_test_build_sha256':binaries,
     'captures':frames,
     'resource_monitor':{k:monitor[k] for k in ('wall_seconds','child_cpu_s','peak_sampled_PSS_MiB','child_block_writes_MiB','artifacts_delta_MiB','flags')}}
dest=Path('evidence/diagnostics/20261214-scaled-components')
dest.mkdir(exist_ok=True)
for x in frames:
    out=dest/x['file']
    if out.exists():require(sha256(out.read_bytes()).hexdigest()==x['sha256'])
    else:shutil.copyfile(Path('tmp',x['file']),out)
path=dest/'evidence.json'
if path.exists():require(json.loads(path.read_text())['cli_and_test_build_sha256']==binaries)
else:path.write_text(json.dumps(doc,indent=2)+'\n')
