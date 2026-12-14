#!/usr/bin/python3
"""Fixed-identity, independently authored fixture controls. No URL or loading option."""
from pathlib import Path
import json,os,struct,subprocess
import verify as v
from display import host,require,run_private,sha
from manifest import WATCH,SEARCH

ROOT=Path('build/isolated/still').resolve()
GUEST=ROOT/'lilt-still-guest'
BINARY=ROOT/'lilt-still'
OUT=Path('tmp/still94').resolve()
def setup(out):
    v.OUT=out;v.EXE=BINARY
    out.mkdir(mode=0o700,parents=True,exist_ok=True)
    require(not out.is_symlink() and out.stat().st_uid==os.geteuid() and not (out.stat().st_mode&0o077),
            'private directory')
    require({p.name for p in ROOT.iterdir()}==
        {'lilt-screen-viewer','lilt-still','lilt-still-guest','clean','LICENSE-DejaVu'},'package contents')
    syms=subprocess.run(['/usr/bin/nm','--format=posix',str(GUEST)],env={'PATH':'/usr/bin:/bin'},
            check=True,text=True,capture_output=True,timeout=4).stdout.splitlines()
    names={s.split()[0].split('@')[0] for s in syms if s}
    require({'observe_transcript','embedded_text_fault','render','socket'}<=names,
            'missing static renderer or socket-denial probe')
    # socket() is used in the common startup test requiring EPERM; the
    # renderer cannot open a socket, or create a session of any kind.
    require(not names&{'run_realm','run_page','request','load_resources','fetch','connect',
                       'recv','send','sendto','sendmsg','recvmsg','recvfrom','g_socket_connect',
                       'g_file_read','gdk_display_open','gdk_display_get_default','g_spawn_async',
                       'entry_source','accept_source','collect_page','wire_seal','inline_source'},
            'active path linked')
    require(not any(n.startswith(('JS_','JSB_','v8_','quickjs_','soup_','gtk_','avcodec_',
                    'XOpenDisplay','gdk_window_','g_subprocess_','g_network_')) for n in names),
            'active dependencies')
    require(not any(s.split()[0]=='snapshot' and s.split()[1]!='d' for s in syms if s),
            'file exporter')
    require('still_policy_complete' in names and not any(n.startswith('gdk_') and n not in {
            'gdk_rgba_parse','gdk_cairo_set_source_rgba','gdk_cairo_set_source_pixbuf',
            'gdk_pixbuf_get_width','gdk_pixbuf_get_height'} for n in names),'unexpected image dependency')
    hashes={p.name:sha(p.read_bytes()) for p in sorted(ROOT.iterdir())}
    require(all(not p.is_symlink() and p.is_file() and p.stat().st_uid==os.geteuid() for p in ROOT.iterdir()),
            'artifacts')
    return hashes

def sample(img,i,meta,stats):
    require(not i and not any(stats.values()),'static channel has interactive metadata')
    require(img.size==(800,600) and meta['matched_source_rgb'],'native surface')
    colors=img.getcolors(maxcolors=480000)
    meta.update(colors=len(colors),not_dominant=480000-max(count for count,color in colors))
def body(content='',head='',policy=v.CSP,extra='',path=WATCH,script='',background='#164963'):
    html=('<!doctype html><html><head><meta charset="utf-8">'+head+
          '<style>body{background:#fff;margin:0}#band{width:530px;height:110px;background:'+background+
          '}#label{margin:24px;width:390px;color:#152c49;font-size:24px}</style>'+
          '</head><body><div id="band" '+extra+'></div>'+
          '<div id="label">Harbour • Δύση • Sábado</div>'+content+script+'</body></html>')
    return v.packet(html,page=path.decode(),policy=policy)
def fixed(frame):
    buf=bytearray(frame)
    struct.pack_into('=I',buf,20,1)
    return buf
def main():
    start=host.now()
    hashes=setup(OUT)
    host.display()
    rows=[]
    def trial(name,packet,probes=None,rc=0,baseline=None):
        def inspect(img,i,meta,stats):
            sample(img,i,meta,stats)
            if probes:v.check_points(img,[(x,y) for x,y,_ in probes],[z for x,y,z in probes],meta)
            if baseline is not None:require(meta['rgb']==baseline,'inert markup changed visible frame')
        row=v.test(name,packet,refuse=rc,check=inspect,still=True)
        require(row['mapped']==(not rc) and len(row['frames'])==int(not rc),'frame budget')
        rows.append(row)
        return row['frames'][0]['rgb'] if not rc else None
    green='#164963';white='#ffffff'
    points=[(0,0,green),(529,109,green),(530,109,white),(529,110,white)]
    original=trial('width-and-height',body(),points)
    require(rows[-1]['frames'][0]['not_dominant']>530*110 and rows[-1]['frames'][0]['colors']>12,
            'expected antialiased text')
    blue='#435ea7'
    other=trial('different-document',body(background=blue),[(512,47,blue),(530,47,white)])
    require(other!=original,'pixel identity')
    inert='<script '+v.JS+'>document.getElementById("band").style.background="#a00001"</script>'
    slot='<script type="application/json">{"keys":[1,2]}</script>'
    ext=''.join('<script '+v.JS+' src="/fixtures/c'+str(i)+'.js"></script>' for i in range(7))
    unknown='<script '+v.JS+' src="https://resources.invalid/out.js?demo=3"></script>'
    trial('inert-dense',body(script=inert*40+slot+ext+unknown),points,baseline=original)
    trial('declarative-inert',body(extra='onclick="this.remove()"',
          head='<link rel="stylesheet" href="https://assets.invalid/print.css">',
          script='<script type="module">throw Error()</script><script>throw 14</script>'),points,baseline=original)
    alt='#9f3c54'
    trial('inline-allowed',body(extra='style="background:'+alt+'"'),[(25,42,alt)])
    trial('attribute-denied',body(extra='style="background:'+alt+'"',
          policy=v.CSP+"; style-src-attr 'none'"),points,baseline=original)
    trial('header-intersection',body(policy=v.CSP+", style-src 'none'"),[(220,67,white),(520,10,white)])
    trial('whole-page-policy',body(policy="default-src 'none'"),rc=4)
    trial('unsupported-data',body(script='<script type="application/json" src="/inert"></script>'),rc=4)
    trial('state-budget',body(script='<script type="application/json">'+'q'*262145+'</script>'),rc=4)
    trial('slot-budget',body(script=inert*97),rc=4)
    trial('oversize-style',body(head='<style>'+' '*262145+'</style>'),rc=4)
    trial('policy-cap',body(policy=v.CSP+"; img-src"+" https:"*255),rc=4)
    trial('rule-cap',body(head='<style>'+'.notes{color:black}'*1025+'</style>'),rc=4)
    trial('missing-glyph',body(content='<p>山</p>'),rc=4)
    trial('text-budget',body(content='<p>'+'q'*8200+'</p>'),rc=4)
    trial('refresh',body(head='<meta http-equiv="refresh" content="1">'),rc=4)
    trial('base-origin',body(head='<base href="https://assets.invalid/">'),rc=4)
    trial('meta-state',body(head='<meta http-equiv="content-security-policy" content="sandbox">'),rc=4)
    for name,packet in [('search',body(path=SEARCH)),('test-origin',body(path=v.PAGE.encode())),
                     ('unapproved-query',body(path=WATCH+b'&option=1')),('redirect',fixed(body())),
                     ('assets',v.packet('<p>Stop</p>',[(WATCH.decode()+'/x.js',v.TLS,'1')],page=WATCH.decode())),
                     ('unconsumed',body()+b'!')]:
        trial(name,packet,rc=3)
    require(hashes==setup(OUT),'binary drift')
    result=dict(start=start,end=host.now(),pins=hashes,rows=rows,
        scope='Fixed label only. Private synthetic inputs; no site contact, scripts, downloaded assets or playback.')
    (OUT/'checks.json').write_text(json.dumps(result,indent=2)+'\n')
    print('PASS',len(rows),'static profiles,',sum(r['mapped'] for r in rows),
          'native readbacks matched host-verified raw RGB, all reaped')
if __name__=='__main__':run_private(__file__,main)
