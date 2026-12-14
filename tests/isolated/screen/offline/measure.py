#!/usr/bin/python3
"""Synthetic geometry controls only. There is no URL, file or network option."""
from pathlib import Path
import os,sys,struct,json,subprocess
import verify as v
from display import host,require
from box import invocation,probe,iso
from manifest import WATCH,SEARCH
from admission import DECISION,GROUP

checker=Path('build/isolated/screen/lilt-watch-admission').resolve()
clean=Path('build/isolated/clean').resolve()
loader=Path('build/isolated/loader').resolve()
LIMIT=2*1024*1024
def identities():
    return {p.name:iso.executable_id(p) for p in (checker,clean,loader)}

def verify_image():
    require(not any(key in os.environ for key in ('DISPLAY','WAYLAND_DISPLAY','XAUTHORITY')),'desktop environment')
    syms=subprocess.run(['/usr/bin/nm','--format=posix',str(checker)],env={'PATH':'/usr/bin:/bin'},capture_output=True,
                         text=True,check=True,timeout=4).stdout.splitlines()
    names={s.split()[0].split('@')[0] for s in syms if s.strip()}
    require({'observe_transcript','measure_document','embedded_text_fault'}<=names,'geometry not linked')
    require(not names&{'run_realm','render','paint','request','load_resources',
                       'g_socket_connect','g_file_read','connect','recv','send','recvmsg','sendmsg','sendto','recvfrom','gdk_display_open',
                       'gdk_display_get_default','FT_Render_Glyph'},'unwanted rendering or session path')
    require(not any(n.startswith(('JS_','JSB_','v8_','quickjs_','soup_','gtk_','avcodec_','cairo_',
                                  'pango_cairo_','XOpenDisplay','gdk_window_')) for n in names),
            'unwanted API')
    require({n for n in names if n.startswith('gdk_')} <=
            {'gdk_rgba_parse','gdk_pixbuf_get_width','gdk_pixbuf_get_height'},'unexpected graphics import')
    # The only socket() caller is the pre-input seccomp refusal self-test
    # in tests/observer/main.c, which checks both INET and UNIX return EPERM.
    require('socket' in names and not any(s.split()[0]=='snapshot' and s.split()[1]!='d' for s in syms if s.strip()),
            'startup check or executable snapshot symbol')
    objects=[checker.parent/(x+'.o') for x in ('admission-input','measure-page','measure-text','composed-style')]
    objects += [Path('build/observer/src')/(x+'.o') for x in ('origin','controls','policy','find','color','identity')]
    objects += [Path('build/observer/media')/x/(x+'.o') for x in ('mse','timeline')]
    externs=subprocess.run(['/usr/bin/nm','-A','-u',*map(str,objects)],env={'PATH':'/usr/bin:/bin'},
                           capture_output=True,text=True,check=True,timeout=4).stdout.splitlines()
    require([line.split(':')[0] for line in externs if line.endswith(' U socket')]==[str(objects[0])],
            'unexpected socket use')
    return identities()

def to_v5(raw):
    # Add no assets. Every primary metadata field, URI, CSP and byte of
    # markup is forwarded exactly as received. Change only envelope version.
    require(40<len(raw)<=LIMIT+16,'size')
    magic,version,n,count,status,hops,ul,ml,cl,bl=struct.unpack_from('=10I',raw)
    require((magic,version,n,count,status,hops)==(0x4f424931,2,len(raw)-16,1,200,0),'single response')
    require(ul==len(WATCH) and ml==9 and 1<=cl<=16384 and bl>0 and 40+ul+ml+cl+bl==len(raw),'document metadata')
    require(raw[40:40+ul]==WATCH and raw[40+ul:40+ul+ml]==b'text/html','fixed origin and media type')
    buf=bytearray(raw)
    struct.pack_into('=I',buf,4,5)
    require(memoryview(buf)[:4]==memoryview(raw)[:4] and memoryview(buf)[8:]==memoryview(raw)[8:],'changed payload')
    return buf

def measure(frame,cmd,digests):
    require(identities()==digests,'identity drift')
    r=probe(checker,cmd,digests[checker.name],frame)
    require(identities()==digests,'identity drift')
    code,total,allowed,missing,denied,errors,why,turns,_,_,changes,video,links,geometry,nodes,*counts=r
    require(not any((turns,errors,changes,video,links)) and len(counts)==8,'not a static response')
    return dict(status=code,decision=DECISION[why],geometry=['not-reached','measured','uncovered','text-limit','failed'][geometry],
                candidates=total,eligible=allowed,missing=missing,denied=denied,dispatches=turns,
                collection_rows=nodes,**dict(zip(GROUP,counts)))

def synthetic():
    pin=verify_image()
    command=invocation(checker)
    def document(markup,**kwargs):
        return v.packet('<html><head><style>div{width:235px;color:#183e46}header{display:flex}</style></head>'
                        '<body>'+markup+'</body></html>',page=kwargs.pop('page',WATCH.decode()),**kwargs)
    def original(frame):
        buf=bytearray(frame)
        struct.pack_into('=I',buf,4,2)
        return buf
    before=host.now()
    rows=[]
    def test(name,frame,decision,geometry,**expected):
        data=measure(frame,command,pin)
        require((data['decision'],data['geometry'])==(decision,geometry),(name,data))
        for key,value in expected.items():require(data[key]==value,(name,key,data))
        rows.append(dict(name=name,summary=data))
        print(name,decision,geometry,flush=True)
    page=document('<header><div>Walking tours • Malmö</div><div>Μάιος</div></header>')
    test('flow',to_v5(original(page)),'supported','measured',candidates=0)
    js='<script '+v.JS+'>throw new Error("does not run")</script>'
    data='<script type="application/json">{"x":2}</script>'
    ext='<script '+v.JS+' src="/assets/controller.js"></script>'
    test('inline',document(data+js),'supported','measured',eligible=1,data=1,dispatches=0)
    test('missing',document(data+js+ext),'scripts','measured',eligible=1,data=1,missing=1,denied=0)
    test('mixed',document(data+js+ext+'<script></script><script type="module">1</script>'),
         'scripts','measured',eligible=1,data=1,denied=2,missing=1,empty=1,module=1)
    test('policy',document('<script>42</script>'),'scripts','measured',policy=1,denied=1)
    test('independent',document('<div>山</div>'+ext),'scripts','uncovered',missing=1)
    test('font',document('<div>山</div>'),'layout','uncovered')
    test('ceiling',document('<div>'+'n'*8200+'</div>'),'layout','text-limit')
    test('policy-decision',document(data,policy="default-src 'none'"),'document_policy','not-reached')
    extras=[(v.ORIGIN+'/assets/control.js',v.TLS,'1')]
    wrong=document('hello',page='https://second.invalid/manual')
    search=document('hello',page=SEARCH.decode())
    plus=document(js,scripts=extras)
    redirected=bytearray(page)
    struct.pack_into('=I',redirected,20,1)
    for name,frame in [('alternate',wrong),('search',search),('subresource',plus),('redirect',redirected)]:
        test(name,frame,'early','not-reached',status=2)
        try:to_v5(original(frame))
        except (AssertionError,RuntimeError,ValueError):pass
        else:raise RuntimeError('input accepted by host')
    test('wrong-version',original(page),'early','not-reached',status=1)
    test('trailing',page+b'x','early','not-reached',status=1)
    require(pin==verify_image(),'binaries changed')
    report=dict(start=before,end=host.now(),pins=pin,rows=rows,
                scope='Independently authored controls only. Geometry, no JS, no pixels, no acquisition.')
    Path('tmp/measure93-fixtures.json').write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',len(rows),'disconnected geometry records, 4 host denials, no JS execution, surfaces or network')
if __name__=='__main__':
    require(sys.argv[1:]==[],'synthetic checks only')
    synthetic()
