#!/usr/bin/python3
"""One fixed HTTPS acquisition per opt-in route, not an interactive browser.
The two VMs receive identical frozen inputs in separate anonymous namespaces.
Only predeclared numeric outcomes or a fixed standard label can leave them.
"""
import json,sys,time
from datetime import datetime,timedelta,timezone
from pathlib import Path
import bundle,lookup,v8_controls
from box import iso,probe,invocation,require
from probe import checks,START
V8=(bundle.ROOT/'v8'/'lilt-bundle').resolve()
PAGE=(V8.parent/'lilt-page').resolve()

def summary(fields):
    t=datetime.now(timezone.utc)
    status,n,admitted,missing,denied,errors,phase,started,index,family,changes,videos,links,stop,nodes,*diag=fields
    require(not (phase&2) or (phase&1))
    require(not (phase&4) or ((phase&3)==3))
    return dict(utc=t.isoformat(),pacific=t.astimezone(timezone(-timedelta(hours=8))).isoformat(),
                elapsed_seconds=round((t-START).total_seconds(),3),status=status,candidates=n,
                admitted=admitted,external_missing=missing,denied=denied,reported_errors=errors,
                js_dispatched=started,first_issue_script=index,first_issue_family=family,
                changed_rows=changes,video_tags=videos,links=links,commit_blocker=stop,
                entry_nodes=nodes,realm_finished=bool(phase&2),dom_commit=bool(phase&4),
                diagnostic=bundle.explain(diag),accepted_media_requests=0,advancing_frames=0)

def main():
    require(sys.argv[1:] in ([],['--live']))
    fixed,digest,cmd,scmd,hint,proof=lookup.verify()
    v8=bundle.pin(V8);vid=iso.executable_id(PAGE)
    require(all(v8[k]==fixed[k] for k in fixed if k!=V8.name))
    vcmd=invocation(V8)
    def validate():
        require(v8==bundle.pin(V8) and fixed==bundle.pin() and vid==iso.executable_id(PAGE)
                and digest==iso.executable_id(lookup.BINARY),'observer identity changed')
    validate()
    bad=v8_controls.rejection_tests()
    require(bad==7)
    inline=checks(PAGE,invocation(PAGE),vid)
    vr,vd=bundle.tests(vcmd,scmd,v8,binary=V8)
    require(len(inline)==20 and len(vr)==20 and len(vd)==14)
    require(vr==proof['controls'] and vd==proof['catalog_checks'],'engine control mismatch')
    validate()
    print('PASS matched bundle and delivery controls; V8 7 rejected mappings and 20 inline cases',flush=True)
    data=dict(classification='Anonymous disconnected script diagnostic only; no public playback or results established',
              revision='one immutable document and resource set; no per-engine acquisition',
              quickjs=proof['binaries'],v8={**v8,PAGE.name:vid},inline=len(inline),
              bundle=len(vr),delivery=len(vd),layout_negatives=bad,entries={})
    if len(sys.argv)==1:return
    def compare(target,blob,result):
        q=summary(result)
        validate()
        begin=time.monotonic()
        hint(target,blob,result)
        validate()
        # A failed second process is a failed comparison, not a reason to
        # discard the first authenticated numeric reply, replay the document,
        # change the VM budget, or infer anything about site functionality.
        data['entries'][target]=dict(quickjs=q,v8=None,lookup_hint=proof['lookup'][target])
        Path('tmp/isolated-dual.json').write_text(json.dumps(data,indent=2)+'\n')
        other=probe(V8,vcmd,v8[V8.name],blob)
        v=summary(other)
        validate()
        require(result[1:5]==other[1:5],'entry authority mismatch')
        require(time.monotonic()-begin<10,'comparison deadline')
        print(target,'V8',v['js_dispatched'],'attempts',v['reported_errors'],'errors',
              'committed',v['dom_commit'],'videos',v['video_tags'],'diagnostic',v['diagnostic'],flush=True)
        data['entries'][target]=dict(quickjs=q,v8=v,lookup_hint=proof['lookup'][target])
    for key in ('watch','search'):
        validate()
        start=time.monotonic()
        entry=bundle.trial(key,cmd,scmd,fixed,compare)
        validate()
        row=data['entries'][key]
        require(time.monotonic()-start<34,'entry budget')
        row['acquisition']={k:entry[k] for k in ('bytes','external','wall_s')}
        row['same_first_family']=row['quickjs']['first_issue_family']==row['v8']['first_issue_family']
        row['same_first_script']=row['quickjs']['first_issue_script']==row['v8']['first_issue_script']
        Path('tmp/isolated-dual.json').write_text(json.dumps(data,indent=2)+'\n')

if __name__=='__main__':main()
