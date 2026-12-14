#!/usr/bin/python3
"""Private synthetic inputs, real native GTK readbacks. No network."""
from pathlib import Path
from PIL import ImageChops,Image
import json
import verify as v
from display import host,run_private,require,sha
v.OUT=Path('tmp/present91').resolve()

def page(css,body):
    return ('<!doctype html><html><head><meta charset="utf-8">'
            '<style>body{margin:0;color:#000000;background:#ffffff}'+css+
            '</style></head><body>'+body+'</body></html>')

def runs(mask):
    spans=[]
    for n,present in enumerate(mask):
        if not present:continue
        if spans and spans[-1][1]==n:spans[-1][1]=n+1
        else:spans.append([n,n+1])
    return spans

def ink(image,rect):
    return image.crop(rect).convert('L').point(lambda n:255 if n<165 else 0)

def state_payload():
    # Reuse the normal bounded discovery and bundle producer. The controller
    # should see exactly the script and state elements already encountered.
    css=('#head{height:65px;padding-top:26px;text-align:center;background:#123042;color:#f5f7e8;font-size:32px}'
         '#note{width:640px;margin-left:80px;margin-top:44px;color:#153142;font-size:24px;line-height:36px}'
         '#status{margin-left:80px;width:640px;height:50px;padding-top:18px;margin-top:38px;'
         'text-align:center;color:#ffffff;font-size:22px}'
         '.pending{background:#764939}.ready{background:#176b62}')
    fragment='Nord • Καλημέρα • Привет • שלום • مرحبا'
    message=('The lighthouse is open. Café tables overlook the harbour, and the afternoon '
             'walk starts after the tide turns. Meet by the first blue gate at 15:30.')
    data='\n  '+json.dumps({'route':message,'title':fragment,'tags':'A &amp; B < C'},ensure_ascii=False)+'\n'
    first="""const data=document.getElementById('state');
    const view=JSON.parse(data.textContent);
    window.ready=(document.scripts.length===3 && document.currentScript===document.scripts.item(2) &&
       data.text===data.textContent && data.text[0]==='\\n' &&
       data.text.endsWith('\\n') && view.tags==='A &amp; B < C' &&
       !window.wasEvaluated && !document.getElementById('future'));"""
    second="""const source=document.getElementById('future');
    const info=JSON.parse(source.text);
    if (window.ready && document.scripts.length===5 && info.items.length===20480 &&
        source.textContent===source.text && info.items.endsWith('К')) {
       document.getElementById('note').textContent=view.route;
       const n=document.getElementById('status');
       n.className='ready';n.textContent=view.title;
    }"""
    big=json.dumps({'items':'К'*20480},ensure_ascii=False)
    markup=('<div id="head">Coastlines / Malmö</div>'
            '<div id="note">Checking the latest walking notes.</div>'
            '<div id="status" class="pending">Waiting for the local edition</div>'
            f'<script type="application/json" id="state">{data}</script>'
            '<script type="application/ld+json">window.wasEvaluated=true;</script>'
            f'<script {v.JS} src="/assets/data.js"></script>'
            f'<script type="Application/Json" id="future">{big}</script>'
            f'<script {v.JS} src="/assets/route.js" integrity="{v.integrity(second)}"></script>')
    frozen,scanner=v.approved(page(css,markup),[(v.ORIGIN+'/assets/data.js',v.TLS,first),
                                               (v.ORIGIN+'/assets/route.js',v.TLS,second)])
    return frozen,scanner,len(big.encode())

def state_map():
    frozen,scanner,size=state_payload()
    def check(img,i,meta,row):
        target=(23,107,98) if i else (118,73,57)
        side=[y for y in range(100,600) if img.getpixel((82,y))==target]
        require(len(side)==68 and side[-1]-side[0]==67,('state color/height',i,side[:5],row))
        bands=runs(ink(img,(78,126,723,side[0])).getprojection()[1])
        require(len(bands)==(3 if i else 1),('new text rows',i,bands))
        require(side[0]==135+len(bands)*36+38,('flow',i,side[0]))
        letters=img.crop((90,side[0],710,side[-1])).convert('L').point(lambda v:255 if v>205 else 0)
        require(sum(letters.getprojection()[0])>150,'missing supported scripts')
        meta.update(marker_y=side[0],text_bands=bands,marker_rgb=target,visible_title=True)
    result=v.test('reading',frozen,2,check=check)
    result.update(discovery_sha=scanner,states=3,largest=size)
    return result

def wrap():
    css=('.narrow{width:112px}.wide{width:350px}#article{font-size:20px;line-height:32px}'
         '#tail{height:20px;width:400px;background:#15665a}')
    body=('<div class="narrow" id="article">AAA AAA AAA AAA AAA AAA</div><div id="tail"></div>'
          f'<script {v.JS}>document.getElementById("article").className="wide"</script>')
    def check(img,i,meta,row):
        expected=1 if i else 3
        width=350 if i else 112
        y=expected*32
        v.check_points(img,[(399,y-1),(399,y),(399,y+19),(399,y+20)],
                       ['#ffffff','#15665a','#15665a','#ffffff'],meta)
        black=ink(img,(0,0,800,y))
        box=black.getbbox();bands=runs(black.getprojection()[1])
        require(box and box[2]<=width and len(bands)==expected,('wrapped rows',box,bands))
        lines=[black.crop((0,a,width,b)).tobytes() for a,b in bands]
        require(len(set(lines))==1,'uneven word breaking')
        meta.update(ink=box,lines=bands,footer_top=y)
    return v.test('wrap',v.packet(page(css,body)),1,check=check)

def multilingual():
    samples=['Café','Cafe\u0301','אב','א','ב','Πύλη','Маяк','مرحبا','م ر ح ب ا']
    body=''.join(f'<div>{s}</div>' for s in samples)
    css='div{font-size:30px;height:54px}'
    def check(img,i,meta,row):
        words=[ink(img,(0,n*54,460,n*54+54)) for n in range(len(samples))]
        bounds=[word.getbbox() for word in words]
        require(all(bounds),'missing glyphs')
        require(ImageChops.difference(words[0],words[1]).getbbox() is None,'decomposed accent')
        pair=runs(words[2].getprojection()[0])
        require(len(pair)==2,('Hebrew spans',pair))
        def trimmed(image):return image.crop(image.getbbox())
        for index,letter in [(0,4),(1,3)]:
            a,b=pair[index]
            glyph=trimmed(words[2].crop((a,0,b,54)))
            standalone=trimmed(words[letter])
            require(glyph.size==standalone.size and glyph.tobytes()==standalone.tobytes(),
                    ('Hebrew visual ordering',index,glyph.size,standalone.size))
        require(bounds[7][2]<bounds[8][2] and len(set(sha(w.tobytes()) for w in words))==len(words)-1,
                'distinct clusters and joined forms')
        meta.update(bounds=bounds,hebrew_visual_order=[4,3],composed_accent_exact=True)
    return v.test('scripts',v.packet(page(css,body)),check=check)

def intrinsic():
    css=('#bar{display:flex;width:740px}.nav{height:60px;font-size:25px;color:#ffffff;'
         'background:#183e46}.next{background:#157260;width:32px;height:60px}')
    html=page(css,'<div id="bar"><div class="nav" id="here">Café</div><div class="next"></div></div>'
                  f'<script {v.JS}>document.getElementById("here").textContent="Walking tours • Malmö";</script>')
    def check(img,i,meta,row):
        slots=runs([img.getpixel((x,52))==(21,114,96) for x in range(800)])
        require(len(slots)==1 and slots[0][1]-slots[0][0]==32,('flex marker',slots))
        left=slots[0][0]
        require((240<=left<=345 if i else 45<=left<=75),('intrinsic width',left))
        require(img.getpixel((left-1,45))==(24,62,70),'preceding label')
        meta.update(intrinsic_px=left,marker_px=32)
    return v.test('preferred',v.packet(html),1,check=check)

def additional():
    css='#state{width:100px;height:64px;font-size:20px}.ok{background:#114488}.bad{background:#223311}'
    start='<div id="state" class="bad"></div>'
    content='Z'*12288
    read=(f'<script type="application/json" id="long">{content}</script>'
          f'<script {v.JS}>const e=document.getElementById("long");'
          'const prior=e.text.length;e.textContent="new";'
          'if(prior===12288 && e.text==="new" && e.textContent==="new")'
          'document.getElementById("state").className="ok"</script>')
    def check(img,i,meta,row):
        v.check_points(img,[(5,60)],['#114488' if i else '#223311'],meta)
    yield v.test('replace',v.packet(page(css,start+read)),1,check=check)
    inert='<script type="application/json">document.getElementById("state").className="ok"</script>'
    yield v.test('data-only',v.packet(page(css,start+inert)),check=check)
    def wide(img,i,meta,row):
        black=ink(img,(0,0,800,600))
        lines=runs(black.getprojection()[1])
        require(len(lines)>5 and black.getbbox()[2]<=280,('long reading',len(lines),black.getbbox()))
        meta['line_count']=len(lines)
    yield v.test('long',v.packet(page('div{font-size:14px;width:280px}', '<div>'+'coast '*56+'</div>')),check=wide)
    for name,markup in [
        ('unsupported-type','<script type="text/unknown">42</script>'),
        ('state-with-src','<script type="application/json" src="/extra"></script>'),
        ('state-nomodule','<script type="application/json" nomodule>7</script>'),
        ('denied-classic',inert+'<script>window.allowed=false</script>'),
        ('over-item','<script type="application/json">'+'a'*262145+'</script>'),
        ('over-total',('<script type="application/json">'+'x'*190000+'</script>')*3),
        ('missing-face','<div>山</div>'),
        ('over-text','<div>'+'w'*8193+'</div>')]:
        yield v.test(name,v.packet(page(css,start+markup)),refuse=4)

def main():
    v.OUT.mkdir(mode=0o700,parents=True,exist_ok=True)
    begin=host.now()
    def hashes():return {p.name:sha(p.read_bytes()) for p in sorted(v.BUNDLE.iterdir()) if p.is_file()}
    binaries=hashes()
    rows=[state_map(),wrap(),multilingual(),intrinsic(),*additional()]
    require(hashes()==binaries,'inventory drift')
    report=dict(began=begin,ended=host.now(),binaries=binaries,rows=rows,
                scope='Synthetic v5, private 800x600 Xvfb, one embedded DejaVu face, no network')
    (v.OUT/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print('validated',len(rows),'profiles',sum(len(r['frames']) for r in rows),'readbacks',
          sum(r['rc']>0 for r in rows),'refusals')
if __name__=='__main__':run_private(__file__,main)
