#!/usr/bin/python3
"""No live mode: compare two local reference images with sealed in-memory paint."""
from pathlib import Path
from datetime import datetime, timezone
import hashlib
import json
import os
import struct
import subprocess
import tempfile
import sys
from PIL import Image, ImageChops
from box import iso, invocation, probe, require
from synthetic import POLICY, response

ROOT=Path('build/isolated')
HTML=Path(__file__).with_suffix('.html').resolve()
CLI=Path('build/lilt').resolve()
INPUT='ff8c4e91b029a2ad598d01ac1ea27ef1fbf77486f4ac0eb38c47f1292556fa75'
RGB=('0a459f46c88512f5c7fe445dae53790d5f1efcd6df2abd86a154db4a1d5a6770',
     '0527997f27d1f21cbe936dcad517e957a88c1be360a2ef1a39bebce922985d79')
# Independent visual controls: backdrop, sun, remaining and filled seek
# track, status light, sail. No private desktop contents or page scripts.
POINTS=[(12,12),(560,175),(440,473),(112,473),(85,509),(283,277)]
COLORS=[['09101e','23304f','334259','334259','ffd39d','2f3e5f'],
        ['09101e','fff4b6','334259','a3f1df','a3f1df','ffeccd']]


def sha(data):
    return hashlib.sha256(data).hexdigest()


def packet(payload):
    return struct.pack('=4I',0x4f424931,2,len(payload),1)+payload


def fixtures():
    """CLI uses the same C renderer. Only safe, known local input here."""
    out=Path('tmp/paint-proof')
    out.mkdir(parents=True,exist_ok=True)
    images=[]
    for i,name in enumerate(('base','painted')):
        path=out/(name+'.png')
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            png=Path(tmp)/'surface.png'
            args=[str(CLI),'--cpu','--js-engine','quickjs','--width','800','--height','600',
                  '--dump','--screenshot',str(png)]
            if i:args.append('--enable-local-scripts')
            env={'PATH':'/usr/bin:/bin','HOME':str(Path(tmp).resolve()),'LANG':'C.UTF-8'}
            res=subprocess.run(args+[str(HTML)],env=env,capture_output=True,check=True,timeout=5,text=True).stdout
            title='Paint committed' if i else 'Paint pending'
            require(('title="'+title+'"') in res and ('scripts=%d errors=0'%i) in res and
                    'truncated=0' in res and 'js_engine=quickjs' in res,'CLI state')
            image=Image.open(png).convert('RGB')
            require(image.size==(800,600) and sha(image.tobytes())==RGB[i],name+' full RGB')
            require([bytes(image.getpixel(x)).hex() for x in POINTS]==COLORS[i],name+' samples')
            images.append(image)
            os.replace(png,path)
    diff=ImageChops.difference(*images)
    r,g,b=diff.split()
    histogram=ImageChops.lighter(ImageChops.lighter(r,g),b).histogram()
    require(sum(histogram[1:])==280000,'changed pixels')


def run():
    require(len(sys.argv)==1,"This offline control takes no input or flags.")
    body=HTML.read_bytes()
    transcript=response('lesson',body,'text/html',POLICY+"; style-src 'unsafe-inline'")
    require(len(transcript)==4203 and sha(transcript)==INPUT,'unrecognized synthetic transcript')
    cli_worker=CLI.parent/'lilt-js'
    clean=(ROOT/'clean').resolve()
    files=[clean,CLI,cli_worker,(ROOT/'lilt-page').resolve(),(ROOT/'paint/lilt-page').resolve()]
    original={p:iso.executable_id(p) for p in files}
    def check_ids():
        require(all(iso.executable_id(p)==h for p,h in original.items()),'executable changed')
    fixtures()
    check_ids()
    earlier,binary=files[-2:]
    data=packet(transcript)
    # Run the identical fixture in the existing (layout-free) observer.
    # Script must fail at the geometry check, before the Promise mutation.
    prior=probe(earlier,invocation(earlier),original[earlier],data)
    # Earlier realm aborts its run on this first script error; issue 63
    # is intentionally unclassified, not the name of a missing interface.
    require(prior==(4,1,1,0,0,0,1,1,1,63,0,0,0,0,37),('no-layout control',prior))
    changed={}
    cmd=invocation(binary)
    for key,before,after in [('origin',b'/lesson',b'/manual'),('nonce',b'Qmx1ZQ==',b'WHh4eA=='),
                             ('style',b'#ffeccd',b'#efedcd'),('script',b'Paint committed',b'Paint discarded')]:
        require(before in transcript and len(before)==len(after))
        check_ids()
        other=packet(transcript.replace(before,after,1))
        a=probe(binary,cmd,original[binary],other)
        require(a==(2,)+(0,)*14,(key,a))
        changed[key]='refused before parsing'
    normal=[]
    for i in range(2):
        check_ids()
        fields=probe(binary,cmd,original[binary],data)
        require(fields[:10]==(0,1,1,0,0,0,31,1,0,0) and fields[10:14]==(1,0,0,0)
                and fields[14]==prior[14],('sealed frame',fields))
        normal.append(fields)
    check_ids()
    require(normal[0]==normal[1],'nondeterministic repeat')
    results={'utc':datetime.now(timezone.utc).isoformat(),'sha256':{str(f.relative_to(Path.cwd())):h
            for f,h in original.items()},'transcript_sha256':INPUT,'viewport':[800,600],
            'reference_rgb':RGB,'changed_pixels':280000,'negative':changed,
            'no_layout':prior,'matches':normal,
            'scope':'Synthetic offline CLI screenshots checked against in-sandbox RGB pins, not network content or media playback.'}
    Path('tmp/paint-proof/report.json').write_text(json.dumps(results,indent=2)+'\n')
    print('PASS: sealed geometry + paint twice, 960000 RGB pixels per pair, 280000 changed, '
          'one no-layout control and four altered transcripts rejected.')


if __name__=='__main__':
    run()
