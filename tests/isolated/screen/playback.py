#!/usr/bin/python3
"""Only private loopback TLS. No network access in the document or UI.
One SourceBuffer, an actual native video tap, a sealed decoder, GTK/X
readbacks and independently timed request/playback cancellation.
"""
from https import (Server,endpoints,broker,CLEAN,GUEST,BRIDGE,MANIFEST,origin)
from display import (Path,UI,CMD,GEOMETRY,VERSION,MAX,INIT,FRAME,FETCH,RESPONSE,
    END,DONE,TAP,host,surface,child,exit_ok,gone,put,get,sha,iso,require,now,run_private)
import time,json,struct,select,ssl
import film
from film import H,W,BYTES,PIECES

DECODE=Path('build/lilt-media').resolve()
PLAYER=DECODE.with_name('lilt-screen-player')
OUT=Path('tmp/movie86-window').resolve()
SLOT,ROLE,OPEN,SAMPLE,FINISHED=2,3,14,15,16
COLORS=dict(ready='f8c077',blocked='ee454a',playing='99e3d1',ended='be9af1')
STEPS=(0,6,12,18)
WIDTHS=(8,114,228,342,456)

class MovieSite(Server):
    def do_GET(self):
        srv=self.server
        site,peer,which=srv.plan
        p=self.path
        ok=(self.client_address[0]=='127.0.0.1' and
             self.headers.get('Origin')==(origin(site) if srv is peer else None) and
             self.headers.get('Host')=='127.0.0.1:'+str(srv.server_port) and
             not any(self.headers.get(k) for k in
                     ('Cookie','Authorization','Proxy-Authorization','Referer','Range')))
        srv.records.append((p,ok,self.connection.version()))
        extra={}
        progressive=getattr(srv,'progressive',False)
        prefix='/stream/' if progressive else '/part/'
        fault_at=4 if progressive else 2
        article,program,csp=film.article(origin(peer).encode(),progressive)
        if srv is site and p=='/film':
            body,mime=article,'text/html'
            extra['Content-Security-Policy']=csp.decode('ascii')
        elif srv is site and p=='/film.js':
            body,mime=program,'text/javascript'
        elif srv is peer and p in [prefix+str(i) for i in range(PIECES)]:
            i=int(p[-1])
            body,mime=film.part(srv.blob,i),'video/mp4'
            extra['Access-Control-Allow-Origin']=origin(site)
            extra['ETag']=film.STREAM_TAG if progressive else film.TAG
            if i==fault_at:
                if which=='rotate':extra['ETag']='"different-movie"'
                if which=='truncated':body=body[:-1]
                if which=='no-cors':extra.pop('Access-Control-Allow-Origin')
                if which=='changed':body=body[:-1]+bytes([body[-1]^1])
                if which=='cancel':
                    srv.waiting.set()
                    if not srv.release.wait(2):return
        else:
            self.send_error(404);return
        try:
            self.send_response(200)
            self.send_header('Content-Type',mime)
            self.send_header('Content-Length',str(len(body)))
            for k,v in extra.items():self.send_header(k,v)
            self.end_headers()
            self.wfile.write(body)
        except (BrokenPipeError,ConnectionResetError,ssl.SSLError):pass
        finally:
            if srv is peer and p==prefix+str(fault_at) and which=='cancel':srv.completed.set()

def requests(site,peer,count):
    require([p[0] for p in site.records]==['/film','/film.js'],'site order')
    prefix='/stream/' if getattr(peer,'progressive',False) else '/part/'
    require([p[0] for p in peer.records]==[prefix+str(i) for i in range(count)],'media order')
    require(all(ok and tls in ('TLSv1.2','TLSv1.3') for path,ok,tls in site.records+peer.records),
            'credentials, origin or TLS check')

def connect(s,b,site,peer):
    progressive=getattr(peer,'progressive',False)
    boot=s.rec(INIT,0,site.server_port,peer.server_port,4 if progressive else ROLE)
    put(b,boot,s.due)
    raw=film.article(origin(peer).encode(),progressive)
    wanted=s.rec(MANIFEST,0,*map(len,raw),2)
    header=get(b,CMD.size,s.due)
    require(header==wanted,'manifest envelope')
    data=get(b,sum(map(len,raw)),s.due)
    require(data==b''.join(raw),'manifest pin')
    requests(site,peer,0)
    return boot+header+data

def preload(s,b,g,site,peer,which):
    for i in range(PIECES):
        query=get(g,CMD.size,s.due)
        require(query==s.rec(FETCH,0,SLOT,i+1,0,0),('expected request',i,CMD.unpack(query)[3:]))
        if i==2 and which in ('stale','skip'):
            msg=list(CMD.unpack(query));msg[4 if which=='stale' else 7]+=1
            put(b,CMD.pack(*msg),s.due)
            exit_ok(b,6,s.due);exit_ok(g,6,s.due)
            requests(site,peer,i)
            return 'rejected'
        put(b,query,s.due)
        if i==2 and which=='cancel':
            require(peer.waiting.wait(.4),'media request missing')
            requests(site,peer,3)
            before=time.monotonic()
            b.stdin.close();g.stdin.close()
            exit_ok(b,9,s.due);exit_ok(g,6,s.due)
            ms=round((time.monotonic()-before)*1000,2)
            require(ms<500,'not interrupted before deadline')
            require(not peer.release.is_set() and not peer.completed.is_set(),'response already sent')
            peer.release.set()
            require(peer.completed.wait(.5),'unreleased response')
            s.cancel_ms=ms
            return 'cancelled'
        reply=get(b,CMD.size,s.due)
        wanted=b'' if i==2 and which in ('rotate','truncated','no-cors','changed') else film.part(peer.blob,i)
        require(reply==s.rec(RESPONSE,0,SLOT,i+1,200 if wanted else 0,len(wanted)),
                ('unexpected reply',i,CMD.unpack(reply)[3:]))
        data=get(b,len(wanted),s.due) if wanted else b''
        require(data==wanted,'part differs from original')
        requests(site,peer,i+1)
        if not wanted or i+1==PIECES:exit_ok(b,0,s.due)
        if i==2 and which=='stale-response':
            msg=list(CMD.unpack(reply));msg[4]^=1
            put(g,CMD.pack(*msg),s.due)
            exit_ok(b,6,s.due);exit_ok(g,6,s.due)
            return 'rejected'
        put(g,reply+data,s.due)
        if not wanted:return 'blocked'
    return 'ready'

def pixel(rgb,x,y):
    first=(800*y+x)*3
    return rgb[first:first+3].hex()
def accept(s,g,state,w=0,decoded=None,label=None):
    n=len(s.frames)
    header=get(g,CMD.size,s.due)
    require(header==s.rec(FRAME,n,*GEOMETRY),'frame envelope')
    rgb=get(g,GEOMETRY[-1],s.due)
    require(pixel(rgb,168,458)==COLORS[state],('DOM signal',state,pixel(rgb,168,458)))
    for x in (4,56,171,285,399,451):
        want='99e3d1' if x<w else '2f425f'
        require(pixel(rgb,184+x,458)==want,('progress',w,x,pixel(rgb,184+x,458)))
    if decoded is not None:
        actual=b''.join(rgb[3*(800*y+160):3*(800*y+160+W)] for y in range(141,141+H))
        require(actual==decoded,'frame is not the image decoded from MSE')
    ack=s.present(header,rgb,label)
    s.frames[-1].update(state=state,progress=w)
    if decoded is not None:s.frames[-1]['video_rgb']=sha(decoded)
    put(g,ack,s.due)
    return ack

def play(s,g,peer,which,stamps):
    capture=which=='reload'
    require(not select.select([g.stdout],[],[],.02)[0],'unexpected autoplay')
    hit=s.input(TAP,400,276)
    start=time.monotonic()
    put(g,hit,s.due)
    header=get(g,CMD.size,s.due)
    require(header==s.rec(OPEN,1,BYTES,W,H,24),'no native video activation')
    blob=get(g,BYTES,s.due)
    require(blob==peer.blob and sha(blob)==film.HASH,'changed or unsealed MSE')
    s.movie_digest=sha(blob)
    with child([str(PLAYER)]) as player:
        put(player,header+blob,s.due)
        for n,i in enumerate(STEPS):
            pts=stamps[i]
            record=get(player,CMD.size,s.due)
            require(record==s.rec(SAMPLE,n+1,i,pts,W,H),'decoder presentation time')
            image=get(player,W*H*3,s.due)
            put(g,record+image,s.due)
            ack=accept(s,g,'playing',WIDTHS[n],image,'frame-'+str(i) if capture else None)
            delta=round((time.monotonic()-start)*1e6)
            require(pts-3000<=delta<pts+900000,'not clocked')
            s.frames[-1].update(pts_us=pts,index=i,elapsed_us=delta)
            if which=='stop':
                require(not select.select([g.stdout,player.stdout],[],[],.03)[0],'second frame before ack')
                before=time.monotonic()
                g.stdin.close();player.stdin.close()
                exit_ok(player,6,s.due);exit_ok(g,6,s.due)
                s.cancel_ms=round(1000*(time.monotonic()-before),2)
                require(s.cancel_ms<500,'slow teardown')
                return False
            put(player,ack,s.due)
        end=get(player,CMD.size,s.due)
        require(end==s.rec(FINISHED,len(STEPS)+1,24,1000000,W,H),'verified decoder EOF')
        exit_ok(player,0,s.due)
        put(g,end,s.due)
        accept(s,g,'ended',WIDTHS[-1],image,'end' if capture else None)
        require(len({f['video_rgb'] for f in s.frames[1:-1]})==len(STEPS),'frozen video')
        require(s.frames[-2]['video_rgb']==s.frames[-1]['video_rgb'],'EOF lost frame')
        require(len(s.inputs)==1,'more than one gesture')
        s.frames[-1].update(pts_us=1000000,elapsed_us=round((time.monotonic()-start)*1e6))
    return True

def done(s,g,asked):
    n=len(s.frames)
    put(g,s.rec(END,n),s.due);g.stdin.close()
    require(get(g,CMD.size,s.due)==s.rec(DONE,n,n-1,asked,n,0),'wrong terminal counts')
    exit_ok(g,0,s.due)

def one(root,site,peer,which,cmd,images,stamps,identities):
    site.plan=peer.plan=site,peer,which
    site.records=[];peer.records=[]
    with surface(OUT,images[UI]) as s,broker(root,images[BRIDGE]) as b:
        require(s.doc not in identities and s.generation not in identities,'not a fresh load')
        identities.update((s.doc,s.generation))
        manifest=connect(s,b,site,peer)
        with child(cmd) as g:
            s.due=time.monotonic()+4
            require(struct.unpack('=4I',get(g,16,s.due))==(iso.READY[0],VERSION,MAX,GEOMETRY[-1]),'ready')
            pid=host.worker(g.pid,GUEST)
            host.verify(pid,GUEST,images[GUEST])
            put(g,manifest,s.due)
            mode=preload(s,b,g,site,peer,which)
            if mode=='ready':
                accept(s,g,mode,label='before' if which=='reload' else None)
                if play(s,g,peer,which,stamps):done(s,g,PIECES)
            elif mode=='blocked':
                accept(s,g,mode)
                done(s,g,3)
            gone(pid)
        record=s.finish(0 if len(s.frames) else 6)
    record.update(case=which,requests=[len(site.records),len(peer.records)],presented=len(s.frames),
                  cancel_ms=getattr(s,'cancel_ms',None),mse_sha256=getattr(s,'movie_digest',None))
    return record

def main():
    import threading
    OUT.mkdir(exist_ok=True,parents=True)
    movie=Path('tmp/movie86/fragmented.mp4').read_bytes()
    require(len(movie)==BYTES and sha(movie)==film.HASH,'controlled input digest')
    frames=json.loads(Path('tmp/movie86-probe.out').read_text())['frames']
    stamps=[round(float(row['best_effort_timestamp_time'])*1e6) for row in frames]
    require(len(stamps)==24 and all(abs(v-i*1e6/24)<=1 for i,v in enumerate(stamps)),'source clock')
    identity=lambda:{path:iso.executable_id(path) for path in (GUEST,BRIDGE,CLEAN,UI,PLAYER,DECODE)}
    images=identity();cmd=host.invocation(GUEST)
    rows=[];identities=set()
    with endpoints(MovieSite) as (root,a,b):
        for srv in (a,b):
            srv.blob=movie;srv.completed=threading.Event()
        for n,case in enumerate(('cancel','reload','rotate','changed','no-cors','truncated',
                                 'stale','skip','stale-response','stop','fresh')):
            require(identity()==images,'role changed')
            print('test',case,flush=True)
            row=one(root,*((a,b) if n%2==0 else (b,a)),case,cmd,images,stamps,identities)
            row['direction']='A->B' if n%2==0 else 'B->A'
            rows.append(row)
            require(identity()==images,'role changed')
    require([f['rgb'] for f in rows[1]['frames']]==[f['rgb'] for f in rows[-1]['frames']],
            'video or chrome changed on reload')
    result=dict(utc=now(),cases=rows,images={k.name:v for k,v in images.items()},
                scope='One synthetic app. Two ephemeral loopback TLS ports, six ordered GETs, sealed AVC, one genuine X button event per play. Silent; no public ingress, audio, continuous playback or adaptive stream.')
    (OUT/'report.json').write_text(json.dumps(result,indent=2)+'\n')
    print('PASS',len(rows),'TLS movie cases,',sum(r['presented'] for r in rows),'visible acks,',
          sum(sum(r['requests']) for r in rows),'verified requests, all reaped')

if __name__=='__main__':run_private(__file__,main)
