#!/usr/bin/python3
"""Build local native v5 responses, never fetch a page. Check geometry
and pixels of the genuine app window, not a hand-drawn target bitmap."""
from pathlib import Path
from PIL import Image
from datetime import datetime,timezone
import sys,re,struct,os,json,select,subprocess,time,random,hashlib,base64
sys.path.insert(0,str(Path(__file__).resolve().parent.parent))
from display import host,run_private,sha,require
BUNDLE=Path('build/isolated/presenter').resolve()
EXE=BUNDLE/'lilt-present'
OUT=Path('tmp/present90').resolve()
ORIGIN='https://lilt.invalid'
PAGE=ORIGIN+'/manual'
CSP="default-src 'none'; script-src 'nonce-LiltDemo89' 'self'; style-src 'unsafe-inline'; base-uri 'none'"
TLS='text/javascript'
JS='nonce="LiltDemo89"'
def record(url,mime,body,policy=''):
    fields=[s.encode() for s in [url,mime,policy,body]]
    return struct.pack('=6I',200,0,*map(len,fields))+b''.join(fields)
def packet(html,scripts=(),*,page=PAGE,policy=CSP):
    buf=record(page,'text/html',html,policy)+b''.join(record(*r) for r in scripts)
    return struct.pack('=4I',0x4f424931,5,len(buf),1+len(scripts))+buf
def integrity(source):
    return 'sha256-'+base64.b64encode(hashlib.sha256(source.encode()).digest()).decode()
def alive():
    result=subprocess.run(['/usr/bin/xdotool','search','--onlyvisible','--name','^Lilt [|] Private surface$'],
        stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True,timeout=2)
    require(result.returncode in (0,1),'window query')
    return result.stdout.strip().splitlines()
def picture(name,xid,step):
    host.display()
    require(alive()==[xid] and host.xcmd('getwindowname',xid)=='Lilt | Private surface','wrong window')
    shape=dict(s.split('=',1) for s in host.xcmd('getwindowgeometry','--shell',xid).splitlines())
    require(shape['WIDTH']=='800' and shape['HEIGHT']=='600' and shape['WINDOW']==xid,'geometry')
    stamp=host.now()
    filename=OUT/(name+'-'+str(step)+'.png')
    host.host('/usr/bin/import','-silent','-window',xid,'-strip','PNG24:'+str(filename))
    img=Image.open(filename).convert('RGB')
    require(img.size==(800,600),'capture dimensions')
    return img,dict(file=filename.name,captured=stamp,rgb=sha(img.tobytes()),png=sha(filename.read_bytes()))
def line(p):
    require(select.select([p.stdout],[],[],4)[0],'no host status')
    text=p.stdout.readline(150)
    require(text.endswith(b'\n') and len(text)<150,'invalid host status')
    return text.decode('ascii').strip()
def pids(p,role):
    status=line(p)
    require(re.fullmatch(role+r' [1-9][0-9]* [0-9]+ [1-9][0-9]*',status),(role,'identity',status))
    ids=[int(x) for x in status.split()[1:] if x!='0']
    require(all(x>1 for x in ids) and len(ids)==len(set(ids)),'incomplete identities')
    return ids
def shutdown(p,boxes,ids,expected):
    header=line(p)
    require(re.fullmatch('BOOTSTRAPS '+str(boxes)+r' [0-9]+',header),('bootstrap',header))
    reaped=int(header.split()[-1])
    require(0<=reaped<=len(ids)-2*boxes,('invalid reparent count',header,ids))
    terminal=line(p)
    require(terminal==expected,('unexpected shutdown',header,terminal))
    # A wrapper can reap its own namespace init, or the parent's
    # subreaper can inherit that exact PID. All identities must be gone.
    for pid in ids:host.gone(pid)
    return dict(processes=len(ids),subreaped=reaped,already_gone=len(ids)-2*boxes-reaped)
def test(name,buf,count=0,errors=0,refuse=0,check=None,*,still=False,selection=None,bound=False):
    require(not alive(),'leftover surface')
    blind=refuse is None
    if blind:require(bound and not still and selection is None,'unscoped observation')
    env={x:os.environ[x] for x in ('DISPLAY','XAUTHORITY')}
    start=host.now()
    with subprocess.Popen([str(EXE)],env=env,bufsize=0,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL) as p:
        try:
            require(p.stdin.write(buf)==len(buf),'incomplete input')
            p.stdin.close()
            captures=[];metadata={}
            ids=pids(p,'GUEST') if refuse!=3 else []
            if bound and refuse!=3:
                detail=line(p)
                require(re.fullmatch(r'STATUS( [0-9]+){4}',detail),'missing handoff status')
                stop,attempts,first,kind=map(int,detail.split()[1:])
                if blind:refuse=4 if stop else 0
                require((stop<=8 or 16<stop<=43) and (bool(stop)==bool(refuse)) and
                        first<=attempts<=96 and kind<=63 and (bool(first)==bool(kind)),
                        'invalid handoff status')
                metadata['decision']=[stop,attempts,first,kind]
            if not refuse:
                if blind:
                    values=line(p)
                    require(re.fullmatch(r'SOURCES( [0-9]+){4}',values),'source counts')
                    selection=tuple(map(int,values.split()[1:]))
                    total,count,absent,denied=selection
                    require(0<attempts==count<=total<=96 and not absent and
                            count+denied==total,'source conservation')
                elif selection is not None:
                    require(not still and count>0 and selection[1]==count and len(selection)==4,
                            'incompatible source modes')
                    require(line(p)=='SOURCES '+' '.join(map(str,selection)),'admission summary')
                info=line(p)
                require(re.fullmatch(r'COMMITTED( [0-9]+){8}',info),(name,'commit',info))
                a,b,c,d,n,entries,videos,links=map(int,info.split()[1:])
                if blind:
                    require(a==b==count and c<=16 and c<=a and n==2 and
                            d<=256 and 0<entries<=256 and max(videos,links)<=65536,'invalid commit')
                else:require((a,b,c,n)==(count,count,errors,2 if count else 1),(name,'counts',info))
                metadata.update(scripts=a,attempted=b,errors=c,changed=d,entries=entries,links=links,videos=videos)
                if selection is not None:metadata['selection']=selection
                for pid in ids:host.gone(pid)
                viewer=pids(p,'VIEWER')
                require(not set(viewer)&set(ids),'unexpected identity reuse')
                ids+=viewer
                xid=None
                for i in range(n):
                    row=line(p)
                    require(re.fullmatch(r'PAINT [1-9][0-9]* '+str(i),row),(name,'invalid frame',row))
                    window=row.split()[1]
                    require(xid in (None,window),'surface changed')
                    xid=window
                    img,meta=picture(name,xid,i)
                    if still:
                        require(info=='COMMITTED 0 0 0 0 1 0 0 0','unexpected still state')
                    if still or selection is not None:
                        require(line(p)=='RGB '+meta['rgb'],'native RGB readback differs from sealed frame')
                        meta['matched_source_rgb']=True
                    if check:check(img,i,meta,metadata)
                    captures.append(meta)
                metadata.update(shutdown(p,2,ids,'REAPED '+str(n)))
            elif refuse==4:
                metadata.update(shutdown(p,1,ids,'REFUSED'))
            else:
                require(re.fullmatch('INCOMPLETE [1-9][0-9]* 1',line(p)) is not None,'outer refusal')
            require(p.wait(timeout=1)==refuse and not p.stdout.read(1),'extra status')
        finally:
            if p.poll() is None:p.terminate();p.wait(timeout=2)
    require(not alive(),'window leak')
    print(name,refuse,len(captures),metadata,flush=True)
    source={} if still or bound else dict(input_sha256=sha(buf),bytes=len(buf))
    return dict(name=name,**source,began=start,ended=host.now(),
                rc=refuse,mapped=bool(captures),closed=True,frames=captures,**metadata)
def pixels(img,coords):
    return ['#'+bytes(img.getpixel(pt)).hex() for pt in coords]
def check_points(img,coords,colors,meta):
    actual=pixels(img,coords)
    require(actual==colors,(coords,colors,actual))
    meta['observed']=[[*xy,c] for xy,c in zip(coords,actual)]
def columns(rng,n):
    # Every run exercises new CSS widths and heights, independently of
    # compiled inputs. A wider/taller panel should push a footer down.
    w1,w2=rng.randint(175,350),rng.randint(405,690)
    h1,h2=rng.randint(74,150),rng.randint(175,260)
    cols=['#%06x'%rng.randint(0,0xe0e0e0) for _ in range(4)]
    require(len(set(cols))==4,'distinct independent colors')
    top=rng.randint(35,85)
    tail=rng.randint(40,90)
    css=('body{margin:0}#guide{background:%s;color:#ffffff;height:%dpx;width:800px;font-size:16px}'
         '.final{background:%s;width:%dpx;height:%dpx}.start{background:%s;width:%dpx;height:%dpx}'
         '#foot{background:%s;width:800px;height:%dpx}'%(cols[0],top,cols[1],w2,h2,cols[2],w1,h1,cols[3],tail))
    html='<html><head><style>'+css+'</style></head><body><div id="guide">New section '+str(n)+'</div>'
    html+='<div id="entry" class="start"></div><div id="foot"></div>'
    js='document.getElementById("entry").className="final";'
    def verify(img,i,meta,row):
        w,h,color=(w2,h2,cols[1]) if i else (w1,h1,cols[2])
        points=[(790,top-1),(0,top),(w-1,top+h-1),(w,top+h-1),
                (w-1,top+h),(790,top+h+tail-1),(0,top+h+tail)]
        check_points(img,points,[cols[0],color,color,'#ffffff',cols[3],cols[3],'#ffffff'],meta)
        require(row['changed']>0,'style commit missing')
    return test('flow-'+str(n),packet(html+f'<script {JS}>{js}</script></body></html>'),1,check=verify)
def approved(html,entries):
    # Use the existing isolated, no-JS scanner with the actual same-origin
    # asset grammar. Never resolve these names: the assets already exist
    # in the local test map. The supervisor receives the v5 formatter's
    # exact bytes, not a path, network handle or a public site switch.
    from manifest import SCAN,parse_tag
    from box import invocation,iso,probe
    from bundle import record as asset,final
    doc=bytearray(packet(html))
    struct.pack_into('=I',doc,4,3)
    digest=iso.executable_id(SCAN)
    rc,seen,n,overflow,denied,faults,phase,*ends=probe(SCAN,invocation(SCAN),digest,doc)
    require((rc,seen,n,overflow,denied,faults,phase)==(0,len(entries),len(entries),0,0,0,0),'scanner')
    by_url={url.encode():(mime.encode(),body.encode()) for url,mime,body in entries}
    files=[]
    for stop in ends[:n]:
        start,path,nonce=parse_tag(html.encode(),stop)
        require(start<stop and nonce==b'LiltDemo89' and path.startswith(b'/assets/'),'asset tag')
        url=ORIGIN.encode()+path
        require(url in by_url,'no undeclared acquisition')
        mime,body=by_url.pop(url)
        files.append(asset(url,body,mime))
    require(not by_url and digest==iso.executable_id(SCAN),'retrieval mismatch')
    submitted=bytes(final(doc,files))
    require(submitted==packet(html,entries),'different encoding')
    return submitted,digest
def narrative():
    css="""body{margin:0;background:#f8f5ec}
    #band{background:#183e46;color:#f8f5ec;font-size:24px;height:58px;padding-top:25px;text-align:center}
    #intro{color:#183e46;font-size:32px;height:52px;padding-top:40px;text-align:center}
    #list{margin-left:60px;width:680px}
    .route,.waiting{color:#ffffff;font-size:24px;height:62px;padding-top:40px;text-align:center}
    .route{background:#157260}.waiting{background:#724941}
    .next{margin-top:12px;background:#efcb80;color:#183e46;font-size:24px;height:62px;padding-top:40px;text-align:center}
    #foot{color:#183e46;font-size:16px;height:48px;padding-top:40px;text-align:center}"""
    article=('<html><head><title>Field journal</title><style>'+css+
             '</style></head><body><div id="band">FIELD NOTES / VOL. 07</div>'
             '<div id="intro">Along the coast</div><div id="list">'
             '<div id="first" class="waiting">Reading the tide log...</div></div>'
             '<div id="foot"><a href="/journal">View all routes</a></div>')
    first='window.segments=["01 / The lighthouse walk","02 / Sheltered cove"];'
    second="""const firstStop=document.getElementById("first");
    if (window.stopCount===2) {
       firstStop.className="route";
       firstStop.textContent=segments[0];
       const nextStop=document.createElement("div");
       nextStop.className="next";
       nextStop.textContent=segments[1];
       document.getElementById("list").appendChild(nextStop);
    }"""
    html=article+f'<script {JS} src="/assets/journal.js" integrity="{integrity(first)}"></script>'
    html+=f'<script {JS}>window.stopCount=window.segments.length;</script>'
    html+=f'<script {JS} src="/assets/route.js"></script></body></html>'
    entries=[(ORIGIN+'/assets/journal.js',TLS,first),(ORIGIN+'/assets/route.js','application/javascript',second)]
    def verify(img,i,meta,row):
        require(row['links']==1 and row['changed']>=2,'link or script output')
        check_points(img,[(10,72),(15,133),(61,180),(722,250),(61,310),(55,310),(724,378)],
                     ['#183e46','#f8f5ec']+(['#157260']*2 if i else ['#724941']*2)+
                     (['#efcb80','#f8f5ec','#efcb80'] if i else ['#f8f5ec']*3),meta)
    blob,digest=approved(html,entries)
    journal=test('journal',blob,3,check=verify)
    journal['discovery']={'scanner':digest,'accepted':len(entries),'delivery':'v5 frozen map'}
    return journal,html,entries
def main():
    OUT.mkdir(mode=0o700,parents=True,exist_ok=True)
    started=host.now()
    hashes={x.name:sha(x.read_bytes()) for x in sorted(BUNDLE.iterdir()) if x.is_file()}
    require(set(hashes)=={'lilt-present','lilt-composed','lilt-screen-viewer','clean','LICENSE-DejaVu'},'unexpected package')
    seed=int.from_bytes(os.urandom(6),'little')
    rng=random.Random(seed)
    rows=[]
    plain='<html><head><style>body{margin:0}#note{background:#21344c;color:#ffffff;height:80px;width:720px;font-size:24px}</style></head><body><div id="note">Travel notes</div>'
    def verify(img,i,meta,row):
        check_points(img,[(708,75),(724,75),(12,86)],['#21344c','#ffffff','#ffffff'],meta)
    rows.append(test('static',packet(plain+'</body></html>'),check=verify))
    for n in range(3):rows.append(columns(rng,n))
    primary,html,entries=narrative()
    rows.append(primary)
    failed=plain+f'<script {JS}>throw new Error("stop");</script></body></html>'
    # Keep the CLI's rejection of a single unhandled classic script.
    rows.append(test('unhandled-single',packet(failed),refuse=4))
    mixed=failed.replace('</body>',f'<script {JS}>document.title="Available";</script></body>')
    rows.append(test('ordinary-error',packet(mixed),2,1,check=verify))
    require(rows[-1]['frames'][0]['rgb']==rows[-1]['frames'][1]['rgb']==rows[0]['frames'][0]['rgb'],'unchanged ordinary error')
    source,mime,body=entries[0]
    for name,buf in [
        ('missing',packet(html,entries[:1])),
        ('wrong-order',packet(html,entries[::-1])),
        ('integrity',packet(html,[(source,mime,body+' '),entries[1]])),
        ('unlisted',packet(plain+'</body></html>',entries)),
        ('nonce',packet(html.replace('LiltDemo89','other',1),entries)),
        ('policy',packet(html,entries,policy=CSP+", script-src 'none'"))]:
        rows.append(test(name,buf,refuse=4))
    for name,buf in [
        ('wrong-origin',packet(html,entries,page='https://archive.invalid/manual')),
        ('off-origin-script',packet(html,[(source.replace('lilt.invalid','archive.invalid'),mime,body),entries[1]])),
        ('bad-mime',packet(html,[(source,'text/plain',body),entries[1]])),
        ('extra',packet(html,entries)+b'!')]:
        rows.append(test(name,buf,refuse=3))
    require(hashes=={x.name:sha(x.read_bytes()) for x in BUNDLE.iterdir() if x.is_file()},'binary drift')
    result=dict(began=started,ended=host.now(),seed=seed,binaries=hashes,rows=rows,
                description='Disconnected synthetic v5, reserved origin, no acquisition, silent independent GTK Xvfb')
    (OUT/'report.json').write_text(json.dumps(result,indent=2)+'\n')
    print('validated',len(rows),'profiles,',sum(len(r['frames']) for r in rows),'native readbacks,',
          sum(r['rc']>0 for r in rows),'refused before GTK, no open windows')
if __name__=='__main__':run_private(__file__,main)
