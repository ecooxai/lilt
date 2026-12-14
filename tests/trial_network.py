#!/usr/bin/python3
"""Test-only synthetic HTTP: bind two fresh loopback ports and no other interfaces."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from threading import Thread
import base64,hashlib,os,subprocess,tempfile,time,ssl,struct,zlib
from pathlib import Path

POLICY="default-src 'none'; script-src 'self'; object-src 'none'; base-uri 'none'"
START=b'document.title="accepted";'
EXACT=b'   <![CDATA[document.title="not executable JavaScript";]]>'
STRINGS=b"""
let verdict=[];
function observe(f){try{f();verdict.push("allowed")}catch(e){verdict.push(e.name)}}
observe(()=>eval("2+2"));
observe(()=>(0,eval)("2+3"));
for(const F of [Function,(function*(){}).constructor,(async function(){}).constructor,
                (async function*(){}).constructor])observe(()=>new F("return 2"));
if (verdict.length===6 && verdict.every(x=>x==="EvalError") && eval(42)===42)
    document.title="six string compilers denied";
"""
BASE=b'<title>initial</title><body onload="document.title=\'ignored\'">'
GOOD='<script src="/code.js"></script>'
def sri(kind,content):
    digest=hashlib.new(kind,content).digest()
    return kind+"-"+base64.b64encode(digest).decode()
def signed(*tokens):
    return '<script integrity="'+" ".join(tokens)+'" src="/code.js"></script>'
def large_fixture(count,total,largest):
    # Synthetic program sizes from the public document inventory only.
    # No real source bodies, script URLs or server state are used.
    programs=[]
    for i in range(count):
        length=largest if i==0 else (total-largest)*i//(count-1)-(total-largest)*(i-1)//(count-1)
        prefix='globalThis.units=0;globalThis.ord=0;' if not i else ''
        prefix+=f'if(ord++!=={i})throw Error("order");units+="'
        suffix='".length;'
        fill=length-len(prefix)-len(suffix)
        assert fill>0
        code=prefix+('p'*fill)+suffix
        assert len(code)==length
        programs.append((code,fill))
    assert sum(len(p[0]) for p in programs)==total
    body=''.join('<script nonce="TGlsdA==">'+code+'</script>' for code,_ in programs)
    for i in range(7):
        body+='<script src="/bundle-'+str(i)+'.js"></script>'
    return body,sum(p[1] for p in programs)

PARTS={
    'chunk-a.js':b"""if(document.currentScript && document.currentScript.id==='entry' &&
                           document.currentScript.src.endsWith('/chunk-a.js'))trace+='A';""",
    'chunk-b.js':b"trace+='B';",
    'chunk-fixed.js':b"if(document.currentScript?.id==='entry')trace+='F';",
    'chunk-other.js':b"trace+='O';",
    'chunk-chain.js':b"""if(document.currentScript?.id==='entry')trace+='C';
        fetch('/chain.json').then(r=>r.json()).then(data=>{
          if(!document.currentScript&&data.id===7){trace+='J';insert(data.source,2)}
        })""",
    'chunk-nested.js':b"trace+='N';insert('/chunk-b.js',2);",
    'chunk-large.js':b"trace+='L';/*"+b'Z'*256000+b'*/',
}
def chunk_page(case,other):
    # A nonce allows the bootstrap. External loads independently require
    # 'self', even when a normal fetch to the same origin is denied.
    token="'nonce-TGlsdA=='"
    policy=POLICY.replace("script-src 'self'","script-src 'self' "+token)
    meta=''
    if case=='policy':policy=policy.replace("script-src 'self' ","script-src ")
    if case=='meta':meta=f'<meta http-equiv="Content-Security-Policy" content="script-src {token}">'
    if case in ('after','chain','queue'):policy+="; connect-src 'self'"
    digest=sri('sha384',PARTS['chunk-a.js'])
    boot="""globalThis.trace='';
    function insert(url,n,hash){
        const e=document.createElement('script');
        e.id='entry';e.async=false;
        if(n===2)e.setAttribute('src',url);else e.src=url;
        if(hash)e.integrity=hash;
        e.onload=function(ev){
            if(ev.target===e && ev.isTrusted && !document.currentScript) trace+=n;
            document.title=trace;
        };
        e.addEventListener('error',ev=>{if(ev.target===e && ev.isTrusted)trace+='!';document.title=trace});
        if(n!==99)document.body.appendChild(e);
        return e;
    }
    """
    cases={
        'ordered':"insert('/chunk-a.js',1);insert('/chunk-b.js',2);",
        'hash':f"insert('/chunk-a.js',1,'{digest}');",
        'mismatch':f"insert('/chunk-b.js',1,'{digest}');",
        'mime':"insert('/chunk-mime.js',1);",
        'status':"insert('/chunk-status.js',1);",
        'policy':"insert('/chunk-never.js',1);",
        'meta':"insert('/chunk-never.js',1);",
        'origin':f"insert('{other}/chunk-never.js',1);",
        'redirect':"insert('/chunk-redirect.js',1);",
        'big':"insert('/chunk-large.js',1);",
        'quota':"for(let k=1;k<=5;k++)insert('/chunk-a.js',k);",
        'nested':"insert('/chunk-nested.js',1);",
        'after':"fetch('/message').then(r=>r.text()).then(t=>{if(t==='hello')insert('/chunk-a.js',1)})",
        'detached':"insert('/chunk-never.js',99);document.title='skipped';",
        'mutation':"""const e=insert('/chunk-fixed.js',1);e.src='/chunk-never.js';
                      e.type='text/plain';e.integrity='late';""",
        'immutable':f"""const e=insert('/chunk-fixed.js',1,'{digest}');e.removeAttribute('integrity');""",
        'removed':"""const e=insert('/chunk-fixed.js',1);e.remove();""",
        'attached':"""const e=insert('/chunk-never.js',99);e.removeAttribute('src');
                      document.body.appendChild(e);e.setAttribute('src','/chunk-fixed.js');
                      e.src='/chunk-never.js';""",
        'subtree':"""const box=document.createElement('section'),inside=document.createElement('div');
                     const second=insert('/chunk-other.js',99),first=insert('/chunk-fixed.js',99);
                     inside.appendChild(first);box.appendChild(inside);box.appendChild(second);
                     document.body.appendChild(box);""",
        'clone':"""const e=insert('/chunk-fixed.js',1);
                   document.body.appendChild(e.cloneNode(true));e.remove();document.body.appendChild(e);""",
        'chain':"""insert('/chunk-chain.js',1);""",
        'queue':"""fetch('/queue.json').then(r=>r.json()).then(data=>{
                     if(!document.currentScript&&data.id===7)trace+='J';document.title=trace});
                   insert('/chunk-fixed.js',1);""",
    }
    return meta+'<script nonce="TGlsdA==">'+boot+cases[case]+'</script>',policy

def form(n,other):
    header=POLICY
    code=GOOD
    mime="text/html"
    if n.startswith('chunk-test-'):code,header=chunk_page(n[11:],other)
    if n in ('large-app','large-search','large-count'):
        header=POLICY.replace("script-src 'self'","script-src 'self' 'nonce-TGlsdA=='")
        if n=='large-count':code='<script nonce="TGlsdA==">document.title="partial"</script>'*97
        else:code=large_fixture(*((40,1421920,859508) if n=='large-app' else (32,1211786,861500)))[0]
    if n in ("budget-dynamic","budget-balance"):
        header=POLICY.replace("script-src 'self'","script-src 'self' 'nonce-TGlsdA=='")
        code='<script src="/debit.js"></script>' if n=="budget-dynamic" else ''
        code+="""<script nonce="TGlsdA==">
        let n=document.createElement('script');n.src='/balance.js';
        n.onload=()=>document.title='released';n.onerror=()=>document.title='retained debit';
        document.body.appendChild(n);</script>"""
    elif n.startswith("budget-"):
        programs={"length":["excess.js"],"status":["missing-big.js","wrong-big.js"],
                  "redirect":["paid.js"],"hops":["hop0.js"]*9,"stopped":[],
                  "deadline":["begin.js","slow.js"],"parent":["begin.js","slow.js"]}
        code=''.join(f'<script src="/{item}"></script>' for item in [*programs[n[7:]],"never.js"])
    if n=="string-policy":code='<script src="/string-policy.js"></script>'
    if n=="string-module":code='<script type="module" src="/string-policy.js"></script>'
    if n=="classics":
        code='<script defer src="/last.js"></script><script src="/first.js"></script><script src="/second.js"></script>'
    if n=="external":code=f'<script src="{other}/foreign.js"></script>'
    if n=="redirect":code='<script src="/redirect.js"></script>'
    if n=="outside":code='<script src="/outside.js"></script>'
    if n=="mislabelled":code='<script src="/wrong.js"></script>'
    if n=="not-found":code='<script src="/missing.js"></script>'
    if n=="missing-header":header=None
    if n=="no-script":header="default-src 'self'; script-src 'none'"
    if n=="no-elements":header="script-src 'self'; script-src-elem 'none'"
    if n=="unknown-policy":header="sandbox; script-src 'self'"
    if n=="cut-policy":code=GOOD+"<meta "+" ".join(f"x{k}" for k in range(64))+' http-equiv="Content-Security-Policy" content="script-src none">'
    if n=="incomplete-tag":code=GOOD+'<div title="unterminated'
    if n=="unclosed-comment":code=GOOD+'<!--'
    if n=="truncated-node":code=GOOD+'<div>'*512
    if n=="invalid-text":return BASE+GOOD.encode()+b"\x00",mime,header
    if n=="source-exact":code=f'<script integrity="{sri("sha256",EXACT)}" src="/exact.js"></script><script src="/second.js"></script>'
    if n=="meta-restricted":code="""<meta http-equiv="Content-Security-Policy" content="script-src 'none'">"""+GOOD
    if n=="unsupported-base":code=f'<base href="{other}/">'+GOOD
    if n=="signed":code=signed(sri("sha256",START))
    if n=="invalid-hash":code=signed(sri("sha256",b"not this text"))
    if n=="multiple-hashes":code=signed(sri("sha256",b"old"),sri("sha512",START))
    if n=="strongest":code=signed(sri("sha256",START),sri("sha512",b"new"))
    if n.startswith("inline-"):
        snippet='globalThis.ready=42;document.title="inline ready";'
        digest=sri('sha384',snippet.encode())
        token="'nonce-T3N0MTIz'" if n in ('inline-nonce','inline-wrong','inline-override','inline-sequence','inline-compiler') else "'"+digest+"'"
        header=POLICY.replace("script-src 'self'","script-src 'self' "+token)
        if n=="inline-override":header+="; script-src-elem 'self'"
        if n=="inline-mismatch":snippet+=" "
        if n=="inline-compiler":snippet="""try{Function("return 1")}catch(e){document.title=e.name}"""
        if n=="inline-unchecked":header="default-src 'none'; script-src 'unsafe-inline'"
        nonce='B4D' if n=='inline-wrong' else 'T3N0MTIz'
        note=f' nonce="{nonce}"' if token.startswith("'nonce-") else ''
        code=f"<script{note}>{snippet}</script>"
        if n=="inline-sequence":code+='<script src="/after-inline.js"></script>'
        if n=="inline-meta":code="""<meta http-equiv="Content-Security-Policy" content="script-src 'self'">"""+code
    if n=="inline":code='<script>document.title="not allowed"</script>'
    if n=="nonclassic":code='<script type="importmap" src="/other.js"></script><script nomodule src="/other.js"></script>'
    if n.startswith("permission-"):code='<script src="/permissions.js"></script>'
    if n in ("denied-media","fresh-a","fresh-b","same"):code=f'<script src="/{n}.js"></script>'
    if n=="wrong-document":mime="application/xhtml+xml"
    if n=="module":
        code='<link rel=modulepreload href="/dep.mjs"><script type=module src="/main.mjs"></script>'
    if n=="module-policy":
        code='<link rel=modulepreload href="/denied.mjs"><script type=module src="/denied.mjs"></script>'
        header="default-src 'none'; script-src 'none'"
    if n=="module-outside":
        code=f'<link rel=modulepreload href="{other}/foreign.mjs"><script type=module src="{other}/foreign.mjs"></script>'
    if n=="module-rejected":
        code='<link rel=modulepreload href="/wrong.js"><script type=module src="/probe.mjs"></script>'
    if n=="module-sri":
        code='<script type=module integrity="'+sri("sha256",b"wrong")+'" src="/main.mjs"></script>'
    if n=="module-async":
        code='<script async src="/first.js"></script><script defer src="/last.js"></script>'
    if n.startswith("cors-"):
        header+="; connect-src "+("'self'" if n=="cors-policy" else other)
        code=f'<script src="/{n}.js"></script>'
        if n=="cors-meta":code="""<meta http-equiv="Content-Security-Policy" content="script-src 'self'; connect-src 'none'">"""+code
    if n.startswith("read-"):
        header += "; connect-src 'none'" if n in ("read-policy","read-xhr-policy") else "; connect-src 'self'"
        code=f'<script src="/{n}.js"></script>'
    if n.startswith(("read-media-","read-dual-")):
        header+="; media-src blob:"
        code='<video id="media" controls></video>'+code
    return BASE+code.encode()+b"</body>",mime,header

def png():
    def chunk(name,data):
        return struct.pack('!I',len(data))+name+data+struct.pack('!I',zlib.crc32(name+data))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('!IIBBBBB',1,1,8,2,0,0,0))+
            chunk(b'IDAT',zlib.compress(b'\0\x01\x02\x03'))+chunk(b'IEND',b''))

def policy_page(name,host,other):
    css='#item{height:56px}'
    attr='width:77px'
    nonce='Test+42=='
    digest=sri('sha256',css.encode())
    inline=sri('sha384',attr.encode())
    header={
      'open':None,
      'base':"default-src 'self'; object-src 'none'",
      'deny':"default-src 'none'; form-action 'none'; base-uri 'none'",
      'allow':("default-src 'none'; img-src "+host+"; form-action 'self'; media-src blob:; "
               "style-src 'none'; style-src-elem 'self' 'nonce-"+nonce+"'; style-src-attr 'unsafe-inline'"),
      'hash':"default-src 'none'; style-src 'unsafe-hashes' '"+digest+"' '"+inline+"'; media-src 'self'",
      'changed':"default-src 'none'; style-src 'unsafe-inline' '"+digest+"' '"+inline+"'; img-src "+other,
      'meta':"default-src *; style-src 'unsafe-inline'; base-uri 'self'",
      'multi':"default-src 'self'; style-src 'unsafe-inline', img-src 'none'; form-action 'none'",
      'first':"img-src 'none'; img-src 'self'; style-src-elem 'none'; style-src 'unsafe-inline'",
      'restrict':"default-src 'none'; script-src 'self'; style-src 'nonce-wrong'; media-src 'none'"
    }[name]
    meta='<meta http-equiv="Content-Security-Policy" content="default-src \'none\'; form-action \'none\'; base-uri \'none\'">' if name=='meta' else ''
    if name=='changed':css+=' '
    body=f"""<!doctype html><html><head>{meta}<base href="/relative/">
    <link rel=stylesheet href="/theme-{name}.css"><style nonce="{nonce}">{css}</style></head>
    <body><div id=item style="{attr}">item</div>
    <img src="/pixel-{name}.png"><video src="/stop.mp4" poster="/poster-{name}.png"></video>
    <form action="/submit"><button type=submit>send</button></form></body></html>"""
    return body.encode(),'text/html',header

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        self.server.requests.append(self.path)
        status=200;mime="text/javascript";header=None;where=None
        name=self.path[1:]
        host=f"{self.server.scheme}://127.0.0.1:{self.server.server_port}"
        other=f"{self.server.scheme}://127.0.0.1:{self.server.other}"
        code={"after-inline.js":b'if(globalThis.ready===42)document.title+=" + external";',
              "string-policy.js":STRINGS,"exact.js":EXACT,"first.js":b"""{
                  const self=document.currentScript, position=document.readyState==='loading'?0:1;
                  const list=document.scripts;
                  if(self instanceof HTMLScriptElement && self.getAttribute('src')==='/first.js' &&
                     self.src===origin+'/first.js' && self.text==='' &&
                     self.async===!!position && !self.defer && list.length===2 &&
                     self.ownerDocument===document && self.isConnected){
                      self.src='/no-request';self.remove();document.body.appendChild(self);
                      if(document.currentScript===self && list[list.length-1]===self)
                          Promise.resolve().then(()=>{if(document.currentScript===self)document.title='pending'});
                      self.addEventListener('load',ev=>{
                          if(ev.isTrusted && document.currentScript===null && document.title==='pending')document.title='first';
                      });
                  }
               }""",
              "main.mjs":b'import {x} from "./dep.mjs";document.title=[document.readyState,x,import.meta.url===origin+"/main.mjs"].join(":")',
              "dep.mjs":b'export const x=await Promise.resolve(42);',
              "probe.mjs":b'import("./wrong.js").catch(e=>document.title=e.name);',
              "second.js":b'document.title+=":second";',
              "last.js":b"""{
                   const c=document.currentScript;
                   if(c && c.src===origin+'/last.js' && c.defer && !c.async && c.text==='' &&
                      document.readyState==='interactive'){
                       Promise.resolve().then(()=>{if(document.currentScript===c)document.title+=':last'});
                       c.addEventListener('load',ev=>{
                           if(!ev.isTrusted || document.currentScript!==null)document.title='unexpected';
                       });
                   }
               }""",
              "fresh-a.js":b'globalThis.privateFixture=42;document.title="sets global";',
              "fresh-b.js":b'document.title=typeof globalThis.privateFixture;',
              "same.js":('if(window.origin==="'+host+'")document.title="correct origin";').encode(),
              "denied-media.js":b'navigator.mediaDevices.getUserMedia({video:true}).catch(e=>document.title=e.name);'}
        allow=[]
        if name=="permissions.js":
            body=b"""(async()=>{
            const policy=document.permissionsPolicy, devices=navigator.mediaDevices,
                  names=['camera','microphone','display-capture'];
            if(policy!==document.featurePolicy||policy.features().join()!=names.join())throw 'policy';
            let same='',peer='';
            for (const name of names) {
                const status=await navigator.permissions.query({name});
                if(!(status instanceof PermissionStatus)||!(status instanceof EventTarget)||
                   status.name!==name||status.state!=='denied'||status.onchange!==null)throw 'status';
                const here=policy.allowsFeature(name),there=policy.allowsFeature(name,'https://example.org');
                if(here!==policy.allowedFeatures().includes(name)||
                    here!==policy.allowsFeature(name,origin)||
                    (here?policy.getAllowlistForFeature(name)[0]!== (there?'*':origin):
                           policy.getAllowlistForFeature(name).length!==0))throw 'list';
                same+=+here;peer+=+there;
            }
            let rejected=0;
            for (const f of [()=>devices.getUserMedia({video:true}),()=>devices.getUserMedia({audio:true}),
                             ()=>devices.getDisplayMedia({video:true})]) {
                try {await f()}catch(e){if(e.name==='NotAllowedError')rejected++}
            }
            try{await navigator.permissions.query({name:'unknown'})}catch(e){if(e instanceof TypeError)rejected++}
            if(rejected!==4||(await devices.enumerateDevices()).length)throw 'capture';
            document.title=same+':'+peer+':denied'
            })().catch(e=>document.title=String(e))"""
        elif name in PARTS:body=PARTS[name]
        elif name in ("queue.json","chain.json"):
            mime="application/json";body=b'{"id":7,"source":"/chunk-other.js"}'
        elif name=='debit.js':status=404;body=b'd'*125000
        elif name=='balance.js':body=b'/*'+b'x'*32768+b'*/'
        elif name=='chunk-mime.js':mime='text/plain';body=PARTS['chunk-b.js']
        elif name=='chunk-status.js':status=404;body=PARTS['chunk-b.js']
        elif name=='chunk-redirect.js':status=302;where=other+'/chunk-never.js';body=b''
        elif name.startswith('bundle-'):
            step=int(name[7:-3]); assert 0<=step<7
            body=(f'globalThis.s=(globalThis.s||"")+"{step}";').encode()
            if step==6:body+=b'document.title=ord+":"+units+":"+s;'
        elif name.startswith('policy-'):body,mime,header=policy_page(name[7:],host,other)
        elif name.startswith(('pixel-','poster-')):body=png();mime='image/png'
        elif name.startswith('theme-'):body=b'#item{margin-left:19px}';mime='text/css'
        elif name.startswith("cors-") and name.endswith(".js"):
            kind=name[5:-3]
            options={'same-only':"{mode:'same-origin'}",'nocors':"{mode:'no-cors'}",
                      'credentials':"{credentials:'include'}",'omit':"{credentials:'omit'}",
                      'custom':"{headers:{'X-Probe':'no'}}",'post':"{method:'POST'}"}.get(kind,'{}')
            url=other+'/peer/'+kind
            if kind=='self':url=host+'/no-request'
            if kind=='scheme':
                url=('http:' if other.startswith('https:') else 'https:')+other.split(':',1)[1]+'/no-request'
            body="""(async()=>{
                const r=await fetch('URL',OPTIONS);
                let label=[r.type,r.status,r.ok,r.headers.get('content-type'),await r.text(),String(r.headers.get('x-unlisted'))].join(':');
                document.title=label+(r.redirected?':'+String(r.url.endsWith('/peer/final')):'')
            })().catch(e=>document.title=e.name)""".replace('URL',url).replace('OPTIONS',options).encode()
        elif name.startswith("peer/"):
            # Only the exact second host assigned to this test may receive a public GET.
            assert self.headers.get_all('Origin')==[other]
            assert all(not self.headers.get(h) for h in ('Cookie','Authorization','X-Probe'))
            key=name[5:];mime='text/plain';body=b'public'
            allow={'absent':[],'mismatch':[host],'opaque':['null'],'star':['*'],'duplicate':[other,other],
                   'list':[other+', '+host],'redirect-deny':[]}.get(key,[other])
            if key=='not-found':status=404;body=b'missing'
            if key in ('follow','redirect-deny','redirect-leave'):
                status=302;where='/peer/final' if key!='redirect-leave' else other+'/no-request'
            if key=='final':body=b'reached'
        elif name.startswith("read-dual-") and name.endswith(".js"):
            fmt=name[10:-3]
            source="""const source=new MediaSource(), media=document.getElementById('media');
              media.src=URL.createObjectURL(source);
              let pending=2;
              function load(kind) {
                const codec=kind==='audio' ? 'ACODEC' : 'VCODEC';
                const stream=source.addSourceBuffer(kind+'/FORMAT; codecs="'+codec+'"');
                let part=0;
                const advance=async()=>{
                  if(part===4){if(--pending===0)source.endOfStream();return;}
                  const reply=await fetch('/track-FORMAT-'+kind+'-'+part++);
                  if(!reply.ok||reply.headers.get('content-type')!==kind+'/FORMAT')throw Error('type');
                  const bytes=await reply.arrayBuffer();
                  stream.appendBuffer(new Uint8Array(bytes));
                };
                stream.onupdateend=()=>advance().catch(e=>document.title=e.name);
                advance().catch(e=>document.title=e.name);
              }
              source.onsourceopen=()=>{load('video');load('audio');};
              source.onsourceended=()=>{document.title='paired:FORMAT';};"""
            video,audio=('avc1.42E01E','mp4a.40.2') if fmt=='mp4' else ('vp9','opus')
            body=source.replace('FORMAT',fmt).replace('VCODEC',video).replace('ACODEC',audio).encode()
        elif name.startswith('track-'):
            _,fmt,kind,part=name.split('-')
            data=TRACKS[fmt][kind];i=int(part);mime=kind+'/'+fmt
            body=data[i*len(data)//4:(i+1)*len(data)//4]
        elif name.startswith("read-media-") and name.endswith(".js"):
            fmt=name[11:-3]
            source="""const source=new MediaSource();
              const tag=document.getElementById('media');
              tag.src=URL.createObjectURL(source);
              source.onsourceopen=()=>{
                const queue=source.addSourceBuffer('video/FORMAT; codecs="VCODEC,ACODEC"');
                let part=0;
                const pump=async()=>{
                  if(part===4){source.endOfStream();return;}
                  const reply=await fetch('/media-FORMAT-'+part++);
                  if(!reply.ok)throw Error('fetch');
                  const bytes=await reply.arrayBuffer();
                  if(!reply.bodyUsed)throw Error('body');
                  queue.appendBuffer(bytes);
                };
                queue.onupdateend=()=>pump().catch(e=>document.title=e.name);
                pump().catch(e=>document.title=e.name);
              };
              source.onsourceended=()=>{document.title=source.readyState+':FORMAT';};"""
            video,audio=('avc1.42E01E','mp4a.40.2') if fmt=='mp4' else ('vp9','opus')
            body=source.replace('FORMAT',fmt).replace('VCODEC',video).replace('ACODEC',audio).encode()
        elif name.startswith("media-"):
            _,fmt,number=name.split("-")
            data=SAMPLES[fmt];i=int(number);mime='video/'+fmt
            body=data[i*len(data)//4:(i+1)*len(data)//4]
        elif name=="bytes":mime='application/octet-stream';body=bytes([0,255,128,16])
        elif name.startswith("read-") and name.endswith(".js"):
            js={
                "read-xhr-events.js":"""const x=new XMLHttpRequest();let states='';
                    x.onreadystatechange=()=>{states+=x.readyState};
                    x.onloadend=()=>{document.title=states+':'+x.responseText+':'+x.status+':'+x.getResponseHeader('Content-Type')};
                    x.open('get','./message');x.send();""",
                "read-xhr-json.js":"""const x=new XMLHttpRequest();x.open('GET','/data?check=A%20B&k=%2B#drop');x.responseType='json';
                    x.addEventListener('load',()=>{if(x.response===x.response&&x.responseURL.endsWith('k=%2B'))document.title='ok:'+x.response.test});x.send();""",
                "read-xhr-bytes.js":"""const x=new XMLHttpRequest();x.open('GET','/bytes');x.responseType='arraybuffer';
                    x.onload=()=>document.title=new Uint8Array(x.response).join(',');x.send();""",
                "read-xhr-blob.js":"""const x=new XMLHttpRequest();x.open('GET','/bytes');x.responseType='blob';
                    x.onload=()=>document.title=x.response.type+':'+x.response.size;x.send();""",
                "read-xhr-redirect.js":"""const x=new XMLHttpRequest();x.open('GET','/redirect-message');x.onload=()=>{
                        document.title=(x.responseURL===origin+'/message')+':'+x.response};x.send();""",
                "read-xhr-missing.js":"""const x=new XMLHttpRequest();x.open('GET','/gone');x.onload=()=>document.title=x.status+':'+x.response;x.send();""",
                "read-xhr-abort.js":"""const x=new XMLHttpRequest();x.open('GET','/no-request');let log='';
                    x.onabort=()=>log+='abort';x.onloadend=()=>log+=':end';x.send();x.abort();document.title=log+':'+x.readyState;""",
                "read-xhr-replace.js":"""const x=new XMLHttpRequest();x.open('GET','/no-request');x.send();x.open('GET','/message');
                    x.onload=()=>document.title=x.status+':'+x.responseText;x.send();""",
                "read-xhr-refuse.js":"""let denied=0;
                    for(let op of ['verb','headers','credentials']){
                       const x=new XMLHttpRequest();x.onerror=()=>document.title='denied:'+(++denied);
                       x.open(op==='verb'?'POST':'GET','/no-request');
                       if(op==='headers')x.setRequestHeader('X-Unsupported','no');
                       if(op==='credentials')x.withCredentials=true;x.send();
                    }""",
                "read-xhr-policy.js":"""const x=new XMLHttpRequest();x.open('GET','/no-request');
                    x.onerror=()=>document.title='denied:'+x.status;x.send();""",
                "read-xhr-cancel-headers.js":"""const x=new XMLHttpRequest();let states='';
                    x.onreadystatechange=()=>{states+=x.readyState;if(x.readyState===2){states+='A';x.abort()}};
                    x.onabort=()=>document.title=states;x.onload=()=>document.title='wrong';
                    x.open('GET','/message');x.send();""",
                "read-xhr-timeout.js":"""const x=new XMLHttpRequest();x.open('GET','/xhr-late');x.timeout=10;
                     x.ontimeout=()=>document.title='timed-out:'+x.status;x.send();""",
                "read-xhr-chained.js":"""const x=new XMLHttpRequest();x.open('GET','/message');
                     x.onload=async()=>{const r=await fetch('/data?check=A%20B&k=%2B');
                     document.title=x.responseText+' '+(await r.json()).test};x.send();""",
                "read-request.js":"""const r=new Request('./message#red',{method:'get',credentials:'omit',mode:'same-origin'});
                    const x=await fetch(r),y=await fetch(new URL('/message',location.href));
                    if(x.url===origin+'/message')document.title=r.method+':'+await x.text()+':'+await y.text();""",
                "read-cancel.js":"""const ac=new AbortController(),reason={flag:1};
                    const r=fetch(new Request('/no-request',{signal:ac.signal}));
                    ac.abort(reason);
                    const e=await r.catch(e=>e);
                    const x=await fetch('/no-request',{signal:AbortSignal.abort()}).catch(e=>e);
                    document.title=(e===reason)+':'+x.name+':'+await (await fetch('/message')).text();""",
                "read-deferred.js":"""const a=new AbortController();
                    const first=fetch('/message'),second=fetch('/no-request',{signal:a.signal});
                    first.then(()=>a.abort('wait'));
                    document.title=((await second.catch(e=>e))==='wait')+':'+await (await first).text();""",
                "read-headers.js":"await fetch('/no-request',{headers:{'X-Custom':'unsupported'}});",
                "read-window.js":"""const source=await fetch('/interval/full',{headers:{Range:'bytes=0-131071'}});
                    const data=new Uint8Array(await source.arrayBuffer());
                    if(source.status===206&&source.ok&&source.headers.get('content-length')==='131072'&&
                       source.headers.get('content-range')==='bytes 0-131071/150000'&&
                       data.length===131072&&data[0]===0&&data[70001]===113&&data[131071]===255)
                       document.title='full range'""",
                "read-window-end.js":"""const rq=new Request('/interval/tail',{headers:[['Range','bytes=149999-150010']]});
                    const r=await fetch(rq);
                    if(r.headers.get('content-range')==='bytes 149999-149999/150000'&&
                       new Uint8Array(await r.arrayBuffer())[0]===239)document.title='final byte'""",
                "read-window-seq.js":"""const [r1,r2]=await Promise.all([fetch('/interval/a',{headers:{range:'bytes=17-55'}}),
                        fetch('/interval/b',{headers:{range:'bytes=257-299'}})]);
                    const r1c=r1.clone(),x2=new Uint8Array(await r2.arrayBuffer());
                    const x1=new Uint8Array(await r1.arrayBuffer()),y=new Uint8Array(await r1c.arrayBuffer());
                    if(x1.length===39&&y[0]===17&&x1[38]===55&&x2.length===43&&x2[0]===1&&x2[42]===43)
                        document.title='stable windows'""",
                "read-window-no.js":"""await fetch('/interval/whole',{headers:{range:'bytes=0-5'}})""",
                "read-window-short.js":"""await fetch('/interval/short',{headers:{range:'bytes=0-5'}})""",
                "read-window-peer.js":"await fetch('"+other+"/no-request',{headers:{range:'bytes=1-7'}})",
                "read-window-abort.js":"""const a=new AbortController();
                   const r=fetch('/no-request',{signal:a.signal,headers:{range:'bytes=0-10'}});a.abort();await r""",
                "read-window-options.js":"""let count=0;
                    for(const value of ['bytes=7-5','bytes=0-131072','bytes=1-2,4-5','bytes=4194304-4194308']){
                      try{await fetch('/no-request',{headers:{Range:value}})}catch(e){if(e.name==='TypeError')count++}
                    }
                    document.title=count+' unsupported options'""",
                "read-cookies.js":"await fetch(new Request('/no-request',{credentials:'include'}));",
                "read-options.js":"await fetch('/no-request',{redirect:'manual'});",
                "read-stream.js":"""const r=await fetch('/message'),c=r.clone();
                    if(!(r instanceof Response)||!(r.body instanceof ReadableStream))throw Error('type');
                    const reader=r.body.getReader(),first=await reader.read();
                    if(!(await reader.read()).done||!r.bodyUsed||!r.body.locked||c.bodyUsed)throw Error('state');
                    reader.releaseLock();
                    const denied=await r.text().then(()=>false,e=>e instanceof TypeError);
                    document.title=new TextDecoder().decode(first.value)+':'+await c.text()+':'+denied;""",
                "read-body.js":"""const r=await fetch('/bytes');
                    let refused=false;try{r.headers.set('content-type','text/plain')}catch(e){refused=e instanceof TypeError}
                    if(!refused||!(r.headers instanceof Headers))throw Error('mutable');
                    const b=await r.blob();document.title=r.type+':'+b.type+':'+b.size;""",
                "read-bytes.js":"""const response=await fetch('/bytes'),data=await response.arrayBuffer();
                    if(response.bodyUsed)document.title=new Uint8Array(data).join(':');""",
                "read-json.js":"""const r=await fetch('/data?check=A%20B&k=%2B#drop');
                    if(r.status!==200||!r.ok||r.redirected||r.bodyUsed||r.headers.get("Content-Type")!=="application/json")throw Error("metadata");
                    const value=await r.json(); if(!r.bodyUsed)throw Error("unconsumed");
                    try{await r.text()}catch(e){document.title="ok:"+value.test+":"+e.name}""",
                "read-spelling.js":"""const suffix='/echo/%41%2e%7a?q=%41%2b%25',r=await fetch(suffix+'#ignore');
                    if(r.url!==window.origin+suffix)throw Error('url');document.title='wire:'+await r.text();""",
                "read-chain.js":"""const x=await fetch('./message'),y=await fetch('/redirect-message');
                    if(!x.redirected&&y.redirected&&y.url===window.origin+'/message')
                    document.title='good:'+await x.text()+':'+await y.text();""",
                "read-cross.js":"await fetch('"+other+"/other-data');",
                "read-outside.js":"await fetch('/outside-data');",
                "read-policy.js":"await fetch('/no-request');",
                "read-size.js":"await fetch('/large');",
                "read-post.js":"await fetch('/no-request',{method:'POST'});",
                "read-missing.js":"const x=await fetch('/gone');document.title=x.ok+':'+x.status+':'+await x.text();",
                "read-syntax.js":"await (await fetch('/malformed')).json();",
                "read-aggregate.js":"""document.title='intermediate';
                  for(let i=0;i<5;i++)await fetch('/short-wait');
                  document.title='complete';""",
                "read-batch.js":"""const all=await Promise.allSettled(Array.from({length:9},()=>fetch('/unit')));
                  if(all.slice(0,8).every(x=>x.status==='fulfilled')&&all[8].status==='rejected')document.title='8 reads, 1 refusal';""",
                "read-credential.js":"""await fetch(window.origin.replace('://','://fixture@')+'/no-request');"""
            }
            body=("(async()=>{"+js[name]+"})().catch(e=>{document.title=e.name})").encode()
        elif name=="data?check=A%20B&k=%2B":mime="application/json";body=b'{"test":7}'
        elif name.startswith("echo/"):mime="text/plain";body=self.path.encode()
        elif name.startswith('interval/'):
            mime='application/octet-stream'
            unit,limits=self.headers['Range'].split('=')
            first,last=map(int,limits.split('-'));last=min(last,149999)
            assert unit=='bytes' and 0<=first<=last<150000
            status=200 if name=='interval/whole' else 206
            body=(bytes(range(256))*586)[first:last+1]
            if name=='interval/short':body=body[:-1]
        elif name=="message":mime="text/plain";body=b"hello"
        elif name=="xhr-late":
            time.sleep(.08);mime="text/plain";body=b"late"
        elif name=="short-wait":
            time.sleep(0.675)
            mime="text/plain";body=b"short"
        elif name=="unit":mime="text/plain";body=b"unit"
        elif name=="redirect-message":status=302;where="/message";body=b""
        elif name=="outside-data":status=302;where=other+"/other-data";body=b""
        elif name=="large":mime="text/plain";body=b"a"*16385
        elif name=="gone":mime="text/plain";status=404;body=b"not here"
        elif name=="malformed":mime="application/json";body=b"nothing"
        elif name in code:body=code[name]
        elif name in ("redirect.js","outside.js"):
            status=302;body=b"";where="/code.js" if name=="redirect.js" else other+"/redirected.js"
        elif name=="excess.js":body=b" "*(131072+1)
        elif name=="missing-big.js":status=404;body=b" "*70000
        elif name=="wrong-big.js":mime="text/plain";body=b" "*65000
        elif name=="paid.js":status=302;body=b" "*131072;where="/never.js"
        elif name in ("hop0.js","hop1.js","hop2.js"):
            status=302;body=b"";where=f"/hop{int(name[3])+1}.js"
        elif name=="hop3.js":status=404;body=START
        elif name=="slow.js":
            time.sleep(0.9)
            self.close_connection=True
            return
        elif name=="missing.js":status=404;body=START
        elif name=="wrong.js":body=START;mime="text/plain"
        elif name.endswith(".js"):body=START
        else:body,mime,header=form(name,other)
        self.send_response(status)
        self.send_header("Content-Length",str(len(body)))
        if name.startswith("interval/") and status==206:
            self.send_header("Content-Range",f"bytes {first}-{last}/150000")
        self.send_header("Content-Type",mime+"; charset=utf-8")
        self.send_header("X-Content-Type-Options","nosniff")
        if header:self.send_header("Content-Security-Policy",header)
        permission={
            'permission-split':'camera=(), microphone=(self), display-capture=()',
            'permission-public':f'camera=*, microphone=("{other}"), display-capture=("{host}")',
            'permission-empty':'camera=(), microphone=(), display-capture=()',
            'permission-conservative':'camera=(unknown), microphone=self, display-capture=()',
            'permission-repeat':'camera=(), camera=*, microphone=(self), display-capture=(self)'
        }.get(name)
        if permission:self.send_header("Permissions-Policy",permission)
        if where:self.send_header("Location",where)
        for value in allow:self.send_header("Access-Control-Allow-Origin",value)
        if name.startswith("peer/"):self.send_header("X-Unlisted","not published")
        try:
            self.end_headers()
            self.wfile.write(body)
        except (ConnectionResetError,BrokenPipeError,ssl.SSLEOFError):
            if name not in ("paid.js","excess.js","wrong-big.js","short-wait"):raise

def test_context(path):
    def openssl(*cmd):
        subprocess.run(["openssl",*cmd],cwd=path,check=True,timeout=10,
                       stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    openssl("req","-x509","-newkey","ec","-pkeyopt","ec_paramgen_curve:P-256","-nodes",
            "-days","1","-subj","/CN=Lilt isolated test CA","-keyout","root.key","-out","root.pem",
            "-addext","basicConstraints=critical,CA:TRUE","-addext","keyUsage=critical,keyCertSign")
    openssl("req","-new","-newkey","ec","-pkeyopt","ec_paramgen_curve:P-256","-nodes",
            "-subj","/CN=Lilt loopback QA","-keyout","host.key","-out","host.req")
    (path/"leaf.cfg").write_text("basicConstraints=critical,CA:FALSE\n"
             "subjectAltName=IP:127.0.0.1\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n")
    openssl("x509","-req","-in","host.req","-CA","root.pem","-CAkey","root.key",
            "-CAcreateserial","-days","1","-extfile","leaf.cfg","-out","host.pem")
    context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(path/"host.pem",path/"host.key")
    return context

def exercise(scheme):
    with ExitStack() as stack:
        work=Path(stack.enter_context(tempfile.TemporaryDirectory(dir="tmp"))).resolve()
        tls=test_context(work) if scheme=="https" else None
        a,b=[stack.enter_context(ThreadingHTTPServer(("127.0.0.1",0),Handler)) for _ in range(2)]
        for primary,secondary in ((a,b),(b,a)):
            primary.scheme=scheme;primary.requests=[];primary.other=secondary.server_port
            if tls:primary.socket=tls.wrap_socket(primary.socket,server_side=True)
            Thread(target=primary.serve_forever,args=(.05,),daemon=True).start()
            stack.callback(primary.shutdown)
        env={**os.environ,"no_proxy":"127.0.0.1","NO_PROXY":"127.0.0.1","NO_AT_BRIDGE":"1"}
        # Even an explicit file-script flag does not activate the real CLI
        # on a network document that a test-only loader would accept.
        result=subprocess.run(["./build/lilt","--enable-local-scripts","--dump","--screenshot",
            str(work/"page.png"),f"{scheme}://127.0.0.1:{a.server_port}/valid"],
            text=True,timeout=8,env=env,capture_output=True)
        if tls:
            assert result.returncode!=0 and not a.requests and not b.requests
        else:
            assert result.returncode==0 and 'title="initial"' in result.stdout and 'scripts=0' in result.stdout
            assert a.requests==["/valid"] and not b.requests
        for primary,secondary in ((a,b),(b,a)):
            before=len(secondary.requests)
            cmd=["./build/trial-loader",str(primary.server_port),str(secondary.server_port)]
            if tls:cmd.append(str(work/"root.pem"))
            out=subprocess.run(cmd,env=env,timeout=18,check=False,stdout=subprocess.PIPE,text=True)
            print(out.stdout,flush=True,end='')
            out.check_returncode()
            assert out.stdout.count('resource policy:')==10
            images={'open','base','allow'}
            styles={'open','base','allow'}
            for case in ('open','base','deny','allow','hash','changed','meta','multi','first','restrict'):
                for kind,ext,allowed in [('pixel','png',images),('poster','png',images),('theme','css',styles)]:
                    path=f'/{kind}-{case}.{ext}'
                    assert primary.requests.count(path)==int(case in allowed),(path,primary.requests.count(path))
            assert '/stop.mp4' not in primary.requests and '/submit' not in primary.requests
            counts.append(out.stdout.count('trial '))
            assert primary.requests.count("/after-inline.js")==1
            for key,shape in [('large-app',(40,1421920,859508)),('large-search',(32,1211786,861500))]:
                assert f'trial {key}: {shape[0]}:{large_fixture(*shape)[1]}:0123456 ok' in out.stdout
            for i in range(7):assert primary.requests.count(f'/bundle-{i}.js')==2
            assert '/chunk-never.js' not in primary.requests
            for path,n in {'a':7,'b':3,'nested':1,'status':1,'mime':1,'redirect':1,'large':1}.items():
                actual=primary.requests.count('/chunk-'+path+'.js')
                assert actual==n,(path,n,actual)
            assert primary.requests.count('/debit.js')==1
            assert primary.requests.count('/balance.js')==2
            assert primary.requests.count('/chunk-fixed.js')==7
            assert primary.requests.count('/chunk-other.js')==2
            assert primary.requests.count('/chunk-chain.js')==1
            assert primary.requests.count('/chain.json')==primary.requests.count('/queue.json')==1
            pos=primary.requests.index('/chunk-chain.js')
            assert primary.requests[pos:pos+3]==['/chunk-chain.js','/chain.json','/chunk-other.js']
            pos=primary.requests.index('/queue.json')
            assert primary.requests[pos+1]=='/chunk-fixed.js'
            assert [x[10:] for x in primary.requests if x.startswith('/interval/')]==['full','tail','a','b','whole','short']
            if counts[-1]==155:
                for fmt,tracks in TRACKS.items():
                    expect=' '.join(k+'='+hashlib.sha256(v).hexdigest() for k,v in tracks.items())+' ok'
                    assert out.stdout.count(expect)==1
                    for k in tracks:
                        for i in range(4):assert primary.requests.count(f'/track-{fmt}-{k}-{i}')==1
                for fmt,payload in SAMPLES.items():
                    assert out.stdout.count('sha256='+hashlib.sha256(payload).hexdigest()+' ok')==1
                    for i in range(4):assert primary.requests.count(f'/media-{fmt}-{i}')==1
            else:assert counts[-1]==151
            assert primary.requests.count("/dep.mjs")==1 and primary.requests.count("/main.mjs")==2
            assert "/denied.mjs" not in primary.requests and "/foreign.mjs" not in primary.requests
            allowed="exact star omit not-found follow final absent mismatch opaque duplicate list redirect-deny redirect-leave".split()
            assert secondary.requests[before:]==['/peer/'+key for key in allowed],secondary.requests[before:]
            assert "/other.js" not in primary.requests
            assert primary.requests.count("/xhr-late")==1
            assert "/no-request" not in primary.requests
            assert 3<=primary.requests.count("/short-wait")<=4
            assert primary.requests.count("/permissions.js")==6
            assert primary.requests.count("/unit")==8
            assert "/never.js" not in primary.requests
            assert primary.requests.count("/begin.js")==2 and primary.requests.count("/slow.js")==2
            for k in range(4):assert primary.requests.count(f"/hop{k}.js")==8
            for one in ("missing-big.js","wrong-big.js","paid.js","excess.js"):assert primary.requests.count("/"+one)==1
            assert primary.requests.count("/string-policy.js")==2
            assert primary.requests.count("/exact.js")==1
            assert primary.requests.count("/code.js")==6,primary.requests
            assert primary.requests.count("/redirect.js")==1 and primary.requests.count("/outside.js")==1

if __name__=='__main__':
    start=time.monotonic()
    counts=[]
    SAMPLES={};TRACKS={}
    if Path("build/lilt-media").exists():
        with tempfile.TemporaryDirectory(prefix="mse-net-",dir="tmp") as folder:
            subprocess.run(["sh","media/mse/fixtures.sh",folder],check=True,timeout=15)
            SAMPLES={fmt:(Path(folder)/("segments."+fmt)).read_bytes() for fmt in ("mp4","webm")}
        with tempfile.TemporaryDirectory(prefix="dual-net-",dir="tmp") as folder:
            subprocess.run(["sh","media/dual/fixtures.sh",folder],check=True,timeout=15)
            TRACKS={fmt:{k:(Path(folder)/(k+'.'+fmt)).read_bytes() for k in ('video','audio')} for fmt in ('mp4','webm')}
    exercise("http")
    exercise("https")
    assert len(counts)==4 and len(set(counts))==1
    print(f"{sum(counts)} isolated trial documents + production HTTP and TLS negative controls passed in {time.monotonic()-start:.3f}s")
