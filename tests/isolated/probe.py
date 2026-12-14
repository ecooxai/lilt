"""Run in private namespaces. Do not send any page bytes until checks pass.
No challenge response, profile, home, GUI, cookies, device grant or proxy."""
from pathlib import Path
from datetime import datetime, timezone, timedelta
import json,sys,time,struct
from box import require,iso,invocation,probe
from synthetic import GOOD, transcript, EXTERNAL, POLICY
from acquire import acquire

ROOT=Path('build/isolated')
WORKER=(ROOT/'lilt-page').resolve()
START=datetime.fromisoformat('2026-12-14T09:02:07+00:00')

def checks(binary,cmd,digest,version=2):
    tests={}
    def run(name,body,expected):
        wire=bytearray(body);struct.pack_into('=I',wire,4,version)
        got=probe(binary,cmd,digest,wire)
        require(got[:7]==expected and got[7]==expected[2],(name,got))
        tests[name]=list(got)
    run('mutation',transcript(GOOD+EXTERNAL),(0,2,1,1,0,0,31) if version==2 else (0,2,1,0,1,0,31))
    run('wrong nonce',transcript(GOOD.replace('Qmx1ZQ==','WHh4eA==')),(0,1,0,0,1,0,0))
    run('untrusted source',transcript('<script>document.title="Rendered"</script>'),(0,1,0,0,1,0,0))
    run('unsupported sandbox',transcript(GOOD,policy=POLICY+'; sandbox'),(3,0,0,0,0,0,0))
    run('redirect',transcript(GOOD,hops=1),iso.MALFORMED)
    run('foreign',transcript(GOOD).replace(b'lilt.invalid',b'test.invalid'),iso.UNPINNED)
    paired="default-src 'none'; script-src 'strict-dynamic' 'nonce-Qmx1ZQ==' https:; base-uri 'self', require-trusted-types-for 'script'"
    def entry(body,policy=paired):
        return transcript(body,policy=policy).replace(b'lilt.invalid/lesson',b'lilt.invalid/manual')
    run('layered positive',entry(GOOD),(0,1,1,0,0,0,31))
    run('layered negative',entry(GOOD,paired+", script-src 'nonce-WHh4eA=='"),(0,1,0,0,1,0,0))
    run('same base',entry('<base href="/resources/">'+GOOD),(0,1,1,0,0,0,31))
    run('other base',entry('<base href="https://other.invalid/">'+GOOD),(3,0,0,0,0,0,7))
    def shipped(body,policy):
        sample=entry(body,policy)
        raw=bytearray(sample[:40])
        base=b"https://www.youtube.com/watch?v=aqz-KE-bpKQ"
        packet=raw+base+sample[40+len(b"https://lilt.invalid/manual"):]
        struct.pack_into('=I',packet,8,len(packet)-16)
        struct.pack_into('=I',packet,24,len(base))
        return packet
    run('exact origin, two effective script lists',shipped(GOOD,paired+", script-src 'unsafe-inline'"),(0,1,1,0,0,0,31))
    run('exact origin, blocking list',shipped(GOOD,paired+", script-src 'none'"),(0,1,0,0,1,0,0))
    run('missing qualifying nonce',shipped(GOOD,"script-src 'unsafe-inline'"),(3,0,0,0,0,0,9))
    import base64,hashlib,re
    body=re.search(r'<script[^>]*>(.*?)</script>',GOOD,re.S)[1].encode('utf8')
    body_sha=base64.b64encode(hashlib.sha256(body).digest()).decode()
    run('matching hash layer',shipped(GOOD,paired+", script-src 'sha256-"+body_sha+"'"),(0,1,1,0,0,0,31))
    run('hash layer wrong',shipped(GOOD,paired+", script-src 'sha256-QVZB' 'unsafe-inline'"),(0,1,0,0,1,0,0))
    run('self is not inline permission',shipped(GOOD,paired+", script-src 'self'"),(0,1,0,0,1,0,0))
    run('fallback blocks inline',shipped(GOOD,paired+", default-src https:"),(0,1,0,0,1,0,0))
    run('ambiguous fallback',shipped(GOOD,paired+", default-src 'strict-dynamic' 'unsafe-inline'"),(3,0,0,0,0,0,9))
    info=GOOD.replace('const marker',"""const meta=document.createElement('meta');
    meta.setAttribute('name','description');meta.setAttribute('content','sample');
    document.head.appendChild(meta);
    if(meta.parentNode!==document.head||document.querySelector('meta')!==meta)throw Error('metadata');
    const marker""")
    run('live nonrendered metadata',shipped(info,paired),(0,1,1,0,0,0,31))
    js=GOOD.replace('const marker',"""let refused=0;
    for (let fn of [()=>{document.body.innerHTML='<b>unsafe</b>'},
         ()=>new DOMParser().parseFromString('<p>none</p>','text/html'),
         ()=>document.createElement('script'), ()=>document.body.setAttribute("onclick","void 0"),
         ()=>setTimeout('void 0', 100),()=>Function("return 4")()])
         try {fn()} catch (e) {refused++}
    if(refused!==6) throw Error('sinks');
    const marker""")
    run('string sinks',transcript(js),(0,1,1,0,0,0,31))
    require(iso.executable_id(binary)==digest)
    print('PASS isolated, anonymous, no egress; policy, mutation, denial checks:',len(tests),flush=True)
    return tests

def main():
    require(sys.argv[1:] in ([],['--live']))
    digest=iso.executable_id(WORKER)
    cmd=invocation(WORKER)
    info={'classification':'One-shot isolated headless Lilt document trial. Not playback or search success.',
        'worker_sha256':digest,'clean_sha256':iso.executable_id(ROOT/'clean'),'loader_sha256':iso.executable_id(ROOT/'loader'),
        'controls':checks(WORKER,cmd,digest),'entries':{}}
    if len(sys.argv)==1:return
    for site in ('watch','search'):
        t=time.monotonic()
        require(iso.executable_id(ROOT/'clean')==info['clean_sha256'] and iso.executable_id(ROOT/'loader')==info['loader_sha256'])
        blob,meta=acquire(site)
        require(iso.executable_id(ROOT/'clean')==info['clean_sha256'] and iso.executable_id(ROOT/'loader')==info['loader_sha256'])
        before=time.monotonic()
        rc,n,accepted,missing,denied,faults,phase,started,idx,kind,changes,videos,links,commit,nodes=probe(WORKER,cmd,digest,blob)
        policy_reason=phase if rc==3 else 0
        if rc==3:phase=0
        require(not (phase&2) or (phase&1))
        require(not (phase&4) or (phase&3)==3)
        require(not (phase&24) or (phase&7)==7)
        now=datetime.now(timezone.utc)
        record=dict(meta,utc=now.isoformat(),pacific=now.astimezone(timezone(-timedelta(hours=8))).isoformat(),
                elapsed_seconds=round((now-START).total_seconds(),3),wall_s=round(time.monotonic()-t,3),
                realm_with_namespace_s=round(time.monotonic()-before,3),status=rc,policy_reason=policy_reason,candidates=n,
                admitted=accepted,external_not_loaded=missing,policy_or_kind_denied=denied,
                js_dispatched=started,first_issue_script=idx,first_issue_family=kind,
                changed_rows=changes,video_tags=videos,links=links,denied_commit_stage=commit,
                entry_nodes=nodes,accepted_media_requests=0,advancing_frames=0,
                reported_errors=faults,prepared=bool(phase&1),realm_finished=bool(phase&2),
                dom_commit=bool(phase&4),count_or_title_changed=bool(phase&8))
        info['entries'][site]=record
        print(site,'status',rc,'candidates',n,'admitted',accepted,'external missing',missing,
              'denied',denied,'errors',faults,'stage',phase,'commit blocker',commit,'first issue',idx,kind,'attempted',started,'changed',changes,'videos/links',videos,links,flush=True)
        Path('tmp/isolated-page.json').write_text(json.dumps(info,indent=2)+'\n')
    require(iso.executable_id(WORKER)==digest)

if __name__=='__main__':main()
