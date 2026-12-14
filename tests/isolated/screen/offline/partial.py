#!/usr/bin/python3
"""Synthetic, network-free source disposition and two-phase rendering."""
from pathlib import Path
import json,struct,subprocess
import verify as v
from display import host,require,run_private,sha
from manifest import SCAN,parse_tag,WATCH
from box import invocation,iso,probe
from bundle import record,final

OUT=Path('tmp/partial95').resolve()
PROFILE=v.CSP+", require-trusted-types-for 'script', script-src 'nonce-LiltDemo89' 'strict-dynamic' https:"
TRIP='globalThis.burned=true;document.getElementById("stage").className="bad";'
FINISH='''const ok = !globalThis.burned && window.chain === GOAL;
const badge = document.getElementById("stage");
badge.className=ok?"done":"bad";badge.textContent=ok?"Collection available":"Unexpected source";'''
INITIAL='''<!doctype html><html><head><meta charset="utf-8">
<style>body{margin:0;background:#f5f4ed;color:#102934;font-size:24px}
#mast{background:#123748;color:white;font-size:28px;padding-top:24px;height:64px;text-align:center}
#stage{margin-left:60px;margin-top:48px;height:80px;padding-top:32px;text-align:center;color:white}
.wait{background:#825a47;width:420px}.bad{background:#88070a;width:580px}.done{background:#136555;width:680px}
#note{margin-top:48px;margin-left:60px;width:630px;line-height:32px}</style></head>
<body><div id="mast">Harbour archive</div><div id="stage" class="wait">Checking collection</div>
<div id="note">Short films from West Quay and the islands. New entries appear each week.</div>'''
END='</body></html>'
def tag(code,attrs=v.JS):
    return '<script '+attrs+'>'+code+'</script>'
def ext(path,code='',extra=''):
    return tag('',v.JS+' src="'+path+'"'+(' integrity="'+v.integrity(code)+'"' if code else '')+extra)
def setup(out,profile="partial"):
    require(profile in ("partial","bound"),"unknown program")
    root=Path("build/isolated",profile).resolve()
    guest=root/("lilt-"+profile+"-guest")
    exe=root/("lilt-"+profile)
    v.EXE=exe;v.OUT=out
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    require(not out.is_symlink() and out.stat().st_mode&0o077==0,'private directory')
    require({p.name for p in root.iterdir()}==
        {'lilt-screen-viewer',exe.name,guest.name,'clean','LICENSE-DejaVu'},'package')
    listing=subprocess.run(['/usr/bin/nm','-P',str(guest)],env={'PATH':'/usr/bin:/bin'},capture_output=True,
                           text=True,timeout=5,check=True).stdout.splitlines()
    names={line.split()[0].split('@')[0] for line in listing if line}
    require({'render','observe_transcript','socket'}<=names and any(n.startswith('JS_New') for n in names),'runtime')
    require(not names&{'request','load_resources','fetch','connect','recv','send','recvfrom','sendto','sendmsg',
                       'recvmsg','gdk_display_open','gdk_display_get_default','g_socket_connect','g_file_read',
                       'g_subprocess_launcher_spawn','g_spawn_async'} and
            not any(n.startswith(('soup_','gtk_','V8_','avcodec_','XOpenDisplay','gdk_window_')) for n in names),
            'active dependency')
    return {p.name:sha(p.read_bytes()) for p in sorted(root.iterdir())}

def dense():
    # Ordinary fixed inputs with a non-executable data row. Every allowed
    # body depends on the preceding one. The external map is prewritten,
    # not a list of requests, and can be consumed only in parser order.
    content=tag('{"collection":8}','type="application/json" id="catalog"')
    content+=tag('window.chain=JSON.parse(document.getElementById("catalog").text).collection;')
    for step in range(38):content+=tag('window.chain++;')
    assets=[]
    for i in range(7):
        if i==3:content+=ext('https://absent.invalid/library.js')
        path='/assets/chapter'+str(i)+'.js'
        code='window.chain=(window.chain==='+str(46+i)+'?window.chain+1:-1);'
        content+=ext(path,code)
        assets.append((v.ORIGIN+path,v.TLS,code))
    content+=tag(FINISH.replace('GOAL','53'))
    html=INITIAL+content+END
    scan=bytearray(v.packet(html,policy=PROFILE))
    struct.pack_into('=I',scan,4,3)
    pin=iso.executable_id(SCAN)
    rc,seen,n,overflow,denied,errors,why,*ends=probe(SCAN,invocation(SCAN),pin,scan)
    require((rc,seen,n,overflow,denied,errors)==(0,8,7,0,1,0) and why,'discovery')
    files=[]
    for offset,(url,mime,source) in zip(ends[:n],assets):
        start,path,nonce=parse_tag(html.encode(),offset)
        require(start<offset and nonce==b'LiltDemo89' and url==v.ORIGIN+path.decode(),'source role')
        files.append(record(url.encode(),source.encode(),mime.encode()))
    payload=bytes(final(scan,files))
    require(iso.executable_id(SCAN)==pin and payload==v.packet(html,assets,policy=PROFILE),'source continuity')
    return payload,pin
def main():
    start=host.now()
    pins=setup(OUT)
    rows=[]
    def inspect(img,i,meta,stats):
        require(stats['changed'] and meta['matched_source_rgb'],'no applied DOM or unmatched RGB')
        v.check_points(img,[(16,12),(64,152),(686,151),(763,151)],
            ['#123748','#136555' if i else '#825a47','#136555' if i else '#f5f4ed','#f5f4ed'],meta)
    def yes(name,buf,plan,errors=0):
        row=v.test(name,buf,count=plan[1],selection=plan,errors=errors,check=inspect)
        require(len(row['frames'])==2 and row['frames'][0]['rgb']!=row['frames'][1]['rgb'],'two states')
        rows.append(row)
    def no(name,buf,rc=4):
        row=v.test(name,buf,refuse=rc)
        require(not row['mapped'] and row['closed'],'uncommitted viewer')
        rows.append(row)
    def packet(content,entries=(),policy=PROFILE):
        return v.packet(INITIAL+content+END,entries,policy=policy)
    begin=tag('window.chain=7;')
    commit=tag(FINISH.replace('GOAL','7'))
    wrong=tag(TRIP,'nonce="Incorrect"')
    missing=ext('/assets/unavailable.js')
    refused=ext('https://absent.invalid/controller.js')
    mixed=packet(begin+wrong+missing+commit)
    yes('all-admitted',packet(begin+commit),(2,2,0,0))
    yes('missing',packet(begin+missing+commit),(3,2,1,0))
    yes('nonce-and-absent',mixed,(4,2,1,1))
    yes('denied-then-eligible',packet(wrong+begin+tag(TRIP,'')+commit),(4,2,0,2))
    yes('module-and-inert',packet(begin+tag(TRIP,v.JS+' type="module"')+tag(TRIP,v.JS+' nomodule')+commit),(4,2,0,2))
    yes('first-error',packet(tag('throw Error("fixture")')+begin+wrong+commit),(4,3,0,1),errors=1)
    source='window.chain=7;'
    entry=(v.ORIGIN+'/assets/begin.js',v.TLS,source)
    permitted=ext('/assets/begin.js',source)
    yes('exact-external',packet(refused+permitted+missing+commit,[entry]),(4,2,1,1))
    payload,scanner=dense()
    yes('source-order',payload,(48,47,0,1))
    require(len({r['frames'][0]['rgb'] for r in rows})==1 and
            len({r['frames'][1]['rgb'] for r in rows})==1,'a skipped or denied source affected output')
    no('none-eligible',packet(wrong+missing))
    no('csp-intersection',packet(begin+commit,policy=PROFILE+", script-src 'none'"))
    no('unsupported-state',packet(begin+tag('{}','type="application/json" src="/data"')+commit))
    no('unknown-policy',packet(begin+commit,policy=PROFILE+", sandbox"))
    no('incomplete-catalog',packet(missing+permitted+commit,[entry]))
    no('extra-resource',packet(begin+commit,[entry]))
    no('denied-resource-supplied',packet(begin+tag('', 'src="/assets/begin.js"')+commit,[entry]))
    no('integrity',packet(begin+permitted+commit,[(entry[0],entry[1],source+' ')]))
    no('script-budget',packet(begin+wrong*95+commit))
    no('wrong-origin',v.packet(INITIAL+begin+commit+END,page=WATCH.decode()),3)
    no('redirected-asset',packet(permitted+commit,[('https://absent.invalid/begin.js',v.TLS,source)]),3)
    no('mime',packet(permitted+commit,[(entry[0],'text/plain',source)]),3)
    no('trailing-bytes',mixed+b'!',3)
    # Original profile stays deliberately all-or-nothing.
    v.EXE=v.BUNDLE/'lilt-present'
    no('unchanged-strict',mixed)
    require(pins==setup(OUT),'binary changed')
    report=dict(start=start,end=host.now(),pins=pins,scanner=scanner,rows=rows,
                scope='Independent authored source fixtures; no network or public JavaScript.')
    (OUT/'checks.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',len(rows),'profile checks,',sum(len(x['frames']) for x in rows),'native RGB checks, strict observer retained')
if __name__=='__main__':run_private(__file__,main)
