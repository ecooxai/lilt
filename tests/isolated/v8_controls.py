#!/usr/bin/python3
"""No live flag or URL input: synthetic-only disconnected V8 entry controls."""
import json,sys,time
from pathlib import Path
from box import iso,require,invocation
from probe import checks
import bundle

def rejection_tests():
    status=dict(VmData="16232 kB",VmRSS="16288 kB")
    mapping=f"100000-{17001*1024*1024:x} ---p 00000000 00:00 0"
    iso.verify_v8_layout(status,mapping)
    wrong=[
        (status,mapping.replace("---p","rw-p")),
        (status,mapping.replace("---p","rwxp")),
        (status,mapping+" /not-anonymous"),
        (status,mapping+"\n"+mapping),
        (dict(status,VmData="98305 kB"),mapping),
        (dict(status,VmRSS="98305 kB"),mapping),
        (status,"100000-200000 ---p 00000000 00:00 0"),
    ]
    for fake,maps in wrong:
        try:iso.verify_v8_layout(fake,maps)
        except RuntimeError:pass
        else:raise RuntimeError("untrusted map or allocation accepted")
    return len(wrong)

def main():
    require(len(sys.argv)==1,"This command only runs synthetic controls")
    start=time.monotonic()
    root=Path("build/isolated/v8").resolve()
    page=root/"lilt-page"
    full=root/"lilt-bundle"
    def pin():
        return {p.name:iso.executable_id(p) for p in (page,full,bundle.SCAN,bundle.LOADER,bundle.CLEAN)}
    fixed=pin()
    rejected=rejection_tests()
    inline=checks(page,invocation(page),fixed[page.name])
    require(fixed==pin())
    existing=bundle.pin(full)
    require(all(fixed[k]==v for k,v in existing.items()))
    complete,catalog=bundle.tests(invocation(full),invocation(bundle.SCAN),existing,binary=full)
    require(fixed==pin())
    record=dict(stamp_s=round(time.monotonic()-start,3),sha256=fixed,inline=len(inline),
                bundle=len(complete),catalog=len(catalog),rejected_bad_maps=rejected,public_documents=0)
    print(json.dumps(record,sort_keys=True))
    Path("tmp/v8-isolated-checks.json").write_text(json.dumps(record,indent=2)+"\n")

if __name__=="__main__":main()
