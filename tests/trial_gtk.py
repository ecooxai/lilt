#!/usr/bin/python3
"""Synthetic HTTPS origins feeding two isolated Lilt GTK media sessions."""
from contextlib import ExitStack
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from threading import Thread
from pathlib import Path
import os,subprocess,tempfile,time
from mse import make_page
from trial_network import test_context,sri,POLICY

class Sender(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def do_GET(self):
        self.server.paths.append(self.path)
        if self.path.startswith(('/video/','/audio/')) and getattr(self.server,'gate',None):
            if not self.server.gate.exists():
                self.server.early.append(self.path)
        match=self.server.files.get(self.path)
        if self.path=='/identity' and hasattr(self.server,'issued'):
            self.server.issued+=1
            match=('application/json',('{"tag":"%s","index":%d}'%(self.server.label,self.server.issued)).encode())
        if self.path=='/hold' and hasattr(self.server,'indicator'):
            match=('text/plain',b'late reply')
        if match is None:
            self.send_error(404);return
        mime,body=match
        self.send_response(200)
        if mime=='text/html':
            policy=POLICY+"; connect-src 'self'; media-src blob:; style-src 'unsafe-inline'"
            if self.path in ('/mp4','/webm') and b'/screen.js' in body:
                code=body.split(b'<script>',1)[-1].split(b'</script>',1)[0]
                allow="'nonce-SW50ZXJuYWw='" if self.path=='/mp4' else "'"+sri('sha256',code)+"'"
                if self.path=='/webm' and getattr(self.server,"scaled",False):
                    allow+=" 'nonce-SW50ZXJuYWw='"
                policy=policy.replace("script-src 'self'","script-src 'self' "+allow)
            self.send_header('Content-Security-Policy',policy)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(body)))
        self.send_header('X-Content-Type-Options','nosniff')
        self.end_headers()
        if self.path=='/hold':
            self.server.indicator.touch()
            time.sleep(.4)
            try:self.wfile.write(body)
            except OSError:pass
        else:self.wfile.write(body)

BOOT=b"""const discarded=document.createElement('video');
const screenNode=document.createElement('video');
if(screenNode.controls||screenNode.width||screenNode.height||screenNode.playsInline)throw Error('defaults');
screenNode.id='screen';screenNode.width=448;screenNode.height=252;
screenNode.controls=true;screenNode.playsInline=true;
screenNode.removeAttribute('controls');if(screenNode.controls)throw Error('presence');
screenNode.controls=true;
if(!screenNode.hasAttribute('controls')||screenNode.getAttribute('width')!=='448'||
   screenNode.height!==252||!screenNode.playsInline)throw Error('reflection');
document.getElementById('slot').appendChild(screenNode);
const launch=document.createElement('button');
launch.setAttribute('type','button');launch.id='start';launch.textContent='Prepare clip';
document.body.appendChild(launch);globalThis.bootstrapReady=true;"""
LAZY="""
    const watched=document.getElementById('screen');
    const tail=document.createElement('div');tail.style.height='1000px';document.body.appendChild(tail);
    let geometry=false,position=0;
    const box=new ResizeObserver(([entry],observer)=>{
        if(entry.target!==watched||entry.contentRect.width!==448||entry.contentRect.height!==252)
            throw Error('size mismatch');
        const css=getComputedStyle(watched);
        if(css.visibility!=='visible'||css.display!=='block'||css.opacity!=='1'||
           css.width!=='448px'||css.height!=='252px')throw Error('not a visible player');
        geometry=true;observer.disconnect();
    });
    const trigger=new IntersectionObserver(([entry],observer)=>{
        const rect=watched.getBoundingClientRect();
        if(!geometry||entry.target!==watched||entry.boundingClientRect.y!==rect.y||
           entry.rootBounds.height!==innerHeight||entry.rootBounds.width!==innerWidth)
            throw Error('stale layout');
        if(position===0&&!entry.isIntersecting&&entry.intersectionRatio===0&&rect.top>innerHeight){
            document.title='waiting:outside';position++;return;
        }
        if(position===1&&entry.isIntersecting&&Math.abs(entry.intersectionRatio-.25)<.005){
            document.title='waiting:quarter';position++;return;
        }
        if(position!==2||!entry.isIntersecting||entry.intersectionRatio<.5||rect.top<0||rect.bottom>innerHeight)
            throw Error('early loading');
        observer.disconnect();begin();
    },{threshold:[0,.5]});
    box.observe(watched);trigger.observe(watched);
"""

def resources(folder,fmt,scaled=False,viewport=False):
    additions={}
    page,total=make_page(folder,fmt,action=fmt=='webm',dual=True,network=True)
    before,script=page.read_text().split('<script>')
    script,after=script.split('</script>')
    before=before.replace('<button id=start type=button>Prepare clip</button>', '')
    before=before.replace('<video id=screen width=448 height=252 controls></video>','<div id=slot></div>')
    assert 'id=start' not in before and '<button' not in before
    assert '<video' not in before and 'id=screen' not in before
    script=script.replace("start.onclick=begin;", "document.getElementById('start').onclick=begin;")
    script=b"if(globalThis.bootstrapReady!==true)throw Error('bootstrap missing');"+script.encode()
    assert len(script)<9000
    if viewport and fmt=='mp4':
        assert script.count(b'begin();')==1
        before=before.replace('<div id=slot>', '<div style="height:1000px"></div><div id=slot>')
        script=script.replace(b'begin();',LAZY.encode())
        assert len(script)<11000
    disclosure=' nonce="SW50ZXJuYWw="' if fmt=='mp4' else ''
    if fmt=='webm':
        assert b"document.getElementById('screen')" in script
        script=script.replace(b"document.getElementById('screen')",b"mount.shadowRoot.getElementById('screen')")
        script=b"if(document.currentScript!==controller)throw Error('unbound script');"+script
        before=before.replace('<div id=slot></div>',
           '<template id=blueprint><video id=screen width=448 height=252 controls playsinline></video>'
           '<button id=start type=button>Prepare clip</button></template>'
           '<template id=unmounted><img src="/unused.png"><link rel=stylesheet href="/unused.css">'
           '<script src="/unused.js"></script></template>'
           '<clip-player id=slot style="display:block"></clip-player>')
        # A generated player must upgrade in place. It deliberately detaches
        # and reconnects its host before the mutation microtask can request
        # the controller. Failure at any link prevents the click from working.
        runtime="""const mount=document.getElementById('slot'),parent=mount.parentNode,ref=mount.nextSibling;
        const controller=document.createElement('script');
        let enters=0,leaves=0,built=0,signals=0;
        const guard=new MutationObserver((records,m)=>{
          if(records.length!==1||records[0].target!==mount||enters!==2||leaves!==1||built!==1||
             signals!==1||!mount.isConnected||mount.querySelectorAll('video').length||
             document.getElementById('screen')||!mount.shadowRoot.getElementById('screen')||
             mount.shadowRoot.querySelector('slot').assignedElements()[0]!==mount.firstChild||
             document.querySelectorAll('#start').length!==1||!mount.hasAttribute('data-ready'))throw Error('player lifecycle');
          m.disconnect();globalThis.bootstrapReady=true;
          controller.src='/screen.js';
          controller.integrity='"""+sri('sha256',script)+"""';
          document.body.appendChild(controller);
        });
        guard.observe(mount,{attributeFilter:['data-ready']});
        customElements.define('clip-player',class extends HTMLElement{
          static get observedAttributes(){return ['data-player']}
          attributeChangedCallback(k,old,v,ns){
            if(k!=='data-player'||old!==null||v!=='mounted'||ns!==null)throw Error('invalid state');
            signals++;this.setAttribute('data-ready','yes');
          }
          disconnectedCallback(){leaves++}
          connectedCallback(){
            if(++enters!==1)return;
            built++;
            const blueprint=document.getElementById('blueprint');
            if(blueprint.firstChild||document.getElementById('screen')||document.getElementById('start')||
               !(blueprint instanceof HTMLTemplateElement)||blueprint.content.ownerDocument===document)
                throw Error('blueprint leaked');
            const part=document.importNode(blueprint.content,true);
            const video=part.getElementById('screen'),launch=part.getElementById('start');
            if(part.ownerDocument!==document||video.ownerDocument!==document||video.isConnected||
               video===blueprint.content.firstElementChild||!video.controls||!video.playsInline||
               video.width!==448||video.height!==252||launch.type!=='button')throw Error('invalid imported player');
            const root=this.attachShadow({mode:'open'}),slot=document.createElement('slot');
            slot.name='commands';launch.slot='commands';slot.id='command-slot';
            root.appendChild(video);root.appendChild(slot);this.appendChild(part);
            if(launch.assignedSlot!==slot||video.getRootNode()!==root||launch.getRootNode()!==document||
               video.getRootNode({composed:true})!==document||root.contains(launch)||this.contains(video))
                throw Error('invalid tree scopes');
            let phases='';
            root.addEventListener('player-ready',e=>{if(e.target===video)phases+='r'});
            this.addEventListener('player-ready',e=>{if(e.target===this&&e.eventPhase===2)phases+='h'});
            video.dispatchEvent(new CustomEvent('player-ready',{composed:true,bubbles:true}));
            if(phases!=='rh')throw Error('invalid composed route');
            if(part.hasChildNodes()||!video.isConnected||!launch.isConnected||!blueprint.content.hasChildNodes()||
               blueprint.content.firstElementChild.isConnected)throw Error('player commit');
            this.setAttribute('data-player','mounted');
          }
        });
        mount.remove();parent.insertBefore(mount,ref);"""
        assert '<clip-player ' in before and 'bootstrapReady=true' in runtime
        if scaled:
            from trial_scale import scale_component
            extra,runtime,additions=scale_component(runtime)
            before+=extra
        tag='<script>'+runtime+'</script>'
        assert 'script src=' not in tag
    else:
        tag='<script'+disclosure+'>'+BOOT.decode()+'</script>'
        tag+='<script src="/screen.js" integrity="'+sri('sha256',script)+'"></script>'
    page=(before+tag+after).encode()
    assert len(page)<(1536*1024 if scaled and fmt=='webm' else 8192)
    files={'/'+fmt:('text/html',page),'/screen.js':('text/javascript',script)}
    for kind in ('video','audio'):
        b=(folder/(kind+'.'+fmt)).read_bytes()
        for part in range(4):
            chunk=b[part*len(b)//4:(part+1)*len(b)//4]
            assert 1<=len(chunk)<=16384
            files[f'/{kind}/{part}']=(kind+'/'+fmt,chunk)
    print('Fixture:',fmt,total,'bytes; eight requests; script bytes',len(script),flush=True)
    return {**files,**additions}

def actions(folder,servers,ports):
    for i,server in enumerate(servers):
        name='AB'[i]
        script=b"""
        let expected='NAME', counter=0;
        async function next() {
          try {
            const a=await fetch('/identity');
            const b=await a.json();
            if (a.status!==200 || b.tag!==expected || b.index!==counter+1)
              throw Error('mixed response');
            document.title=expected+':'+(++counter);
          } catch(e) {
            document.title=e instanceof TypeError&&counter===8?expected+':quota':'unexpected:'+e.name;
          }
        }
        document.getElementById('step').onclick=next;
        document.getElementById('hold').onclick=async()=>{
          const r=await fetch('/hold');
          document.title='unexpected:'+await r.text();
        };
        next();
        """.replace(b'NAME',name.encode())
        page=('<!doctype html><title>Loading</title><main>'
              '<button type=button id=step>Read next</button>'
              '<button type=button id=hold>Wait for next</button></main>'
              '<script src="/actions.js" integrity="'+sri('sha256',script)+'"></script>').encode()
        server.files={'/actions':('text/html',page),'/actions.js':('text/javascript',script)}
        server.paths=[];server.label=name;server.issued=0;server.indicator=folder/'receiving'
    p=subprocess.run(['./build/trial-gtk',*ports,str((folder/'root.pem').resolve()),'events'],
        timeout=16,env={**os.environ,'no_proxy':'127.0.0.1','NO_PROXY':'127.0.0.1',
        'NO_AT_BRIDGE':'1','SDL_AUDIODRIVER':'dummy','XDG_CONFIG_HOME':str(folder.resolve())},
        stdout=subprocess.PIPE,text=True)
    print(p.stdout,flush=True)
    p.check_returncode()
    assert 'TLS actions: two live tabs' in p.stdout
    assert servers[0].paths==['/actions','/actions.js']+['/identity']*8
    assert servers[1].paths==['/actions','/actions.js','/identity','/identity','/hold']

def check(scaled=False,viewport=False):
    start=time.monotonic()
    with ExitStack() as stack:
        folder=Path(stack.enter_context(tempfile.TemporaryDirectory(prefix='dual-trial-gui-',dir='tmp')))
        subprocess.run(['sh','media/dual/fixtures.sh',str(folder)],check=True,timeout=15)
        tls=test_context(folder.resolve())
        ports=[]
        servers=[]
        for fmt in ('mp4','webm'):
            server=stack.enter_context(ThreadingHTTPServer(('127.0.0.1',0),Sender))
            server.files=resources(folder,fmt,scaled,viewport)
            if viewport and fmt=='mp4':
                server.gate=folder/'allow-media'
                server.early=[]
            server.scaled=scaled
            server.paths=[]
            server.socket=tls.wrap_socket(server.socket,server_side=True)
            Thread(target=server.serve_forever,args=(.05,),daemon=True).start()
            stack.callback(server.shutdown)
            servers.append(server)
            ports.append(str(server.server_port))
        env={**os.environ,'no_proxy':'127.0.0.1','NO_PROXY':'127.0.0.1',
             'NO_AT_BRIDGE':'1','SDL_AUDIODRIVER':'dummy','XDG_CONFIG_HOME':str(folder.resolve())}
        p=subprocess.run(['./build/trial-gtk',*ports,str((folder/'root.pem').resolve()),*(['scale'] if scaled else ['viewport'] if viewport else [])],
                         timeout=23,env=env,stdout=subprocess.PIPE,text=True)
        print(p.stdout,flush=True)
        for server in servers:
            print('HTTPS requests:',server.paths,flush=True)
            assert sorted(server.paths)==sorted(server.files)
        p.check_returncode()
        assert p.stdout.count('Event broker: action 1, 8 replies')==1
        if viewport:
            assert not servers[0].early and servers[0].gate.is_file()
            assert p.stdout.count('Lazy GTK ')==3
            assert '0.000 visible, waiting:outside' in p.stdout
            assert '0.250 visible, waiting:quarter' in p.stdout
            assert '1.000 visible, ready:mp4:' in p.stdout
            assert p.stdout.count('Event broker: action 3, 8 replies')==1
            print("Viewport: 0%, 25%, 100%; no early media, one threshold-triggered load")
        assert p.stdout.count('MSE state ')==13 and p.stdout.count('Visible frame ')==5
        assert p.stdout.count('TLS GUI: ')==2 and p.stdout.count('Pause acknowledged')==1
        assert 'ended:mp4:' in p.stdout and 'playing:webm:' in p.stdout
        if scaled:
            assert "Private synthetic page:" in p.stdout
            assert servers[1].paths[1:8]==[f'/catalog/{i}.js' for i in range(7)]
            assert servers[1].paths[8]=='/screen.js'
        elif not viewport:
            actions(folder,servers,ports)
    print("Bootstrap: nonce and hash, SRI, generated buttons, click and playhead OK")
    print("Dynamic video: two generated players, detached decoy omitted, dimensions and controls reflected")
    print("Template player: inert source, imported video and button, zero unused script/style/image requests")
    print("Shadow player: scoped screen, assigned light control, composed readiness and frame projection")
    print("Custom player: one upgrade and mount, observed state, two connections, one detach, one controller")
    print("Runtime controller: hash-authorized bootstrap inserted a same-origin SRI script before a WebM click")
    print(f'Private HTTPS GTK: {27 if scaled else 20} requests, 16 media parts, 13 states, 5 frames, 2 origins in {time.monotonic()-start:.3f}s')

if __name__=='__main__':
    import argparse
    arg=argparse.ArgumentParser()
    group=arg.add_mutually_exclusive_group()
    group.add_argument('--scale',action='store_true',help='larger generated component inventory')
    group.add_argument('--viewport',action='store_true',help='wait for the generated video to cross half visibility')
    args=arg.parse_args()
    check(args.scale,args.viewport)
