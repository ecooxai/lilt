#!/usr/bin/python3
"""Run the same pinned JS cohorts through both real browser/worker pairs.

From the repository root, use /usr/bin/python3 tests/monitor.py vm-compare
/usr/bin/python3 tools/engine_compare.py. Requires a built dual package and the
same Chrome, Node, fixture inputs and dependencies as each original suite.
"""
import argparse
from collections import Counter
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parent.parent
PROGRAM = ROOT / "build" / "lilt"
VM = {"quickjs":"lilt-js", "v8":"lilt-js-v8"}
# These cohorts are separate, not intended to estimate a whole WPT pass rate.
SIZES = {"dom":123, "query":98, "utf8":72, "body":69, "stream":66,
         "request":183, "abort":40, "media":64, "mutation":65, "custom":45,
         "template":21, "shadow":42, "dynamic":22, "modules":27}


def check(ok, message):
    if not ok:raise ValueError(message)


def sha(path):
    h=hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda:source.read(1024*1024),b""):h.update(chunk)
    return h.hexdigest()


def digest(value):
    return hashlib.sha256(json.dumps(value,sort_keys=True).encode()).hexdigest()


def cases(suite, d):
    if suite=="dynamic":
        records=[((v["test"],v["reference"]),v["status"],v["scripts"],v["off_scripts"])
                 for v in d["rows"]]
        return records, lambda v:v[1]=="MATCH", None
    if suite=="modules":
        records=[((v["name"], v["group"]),v["status"],v["expected"],v["chrome"],v["lilt"])
                 for v in d["tests"]]
        return records, lambda v:v[1]=="match", None
    if suite=="dom":
        flat=[dict(v,file=f["path"]) for f in d["files"] for v in f["tests"]]
    else:
        flat=d["tests"] + d.get("project_tests",[])
    serial=Counter()
    records=[]
    for v in flat:
        group=v.get("group")
        serial[v["file"]]+=1
        key=(v["file"],v.get("index",serial[v["file"]]),v["name"])
        origin=v.get("chrome_original",v.get("chrome_wpt"))
        records.append((key,v.get("strict",v.get("lilt")),v["lilt_adapter"],origin,
                        v["chrome_adapter"],group=="project" or v["file"]=="project"))
    guards=[v for v in records if v[-1]]
    core=[v for v in records if not v[-1]]
    # Some cohorts store the project vectors under a descriptive group/file.
    if suite=="media" and "project_tests" in d:
        split=len(d["tests"])
        core,guards=records[:split],records[split:]
    return core,lambda v:v[1]=="pass",guards


def compare(name, reports, ids):
    total=SIZES[name]
    records={}; summary={"total":total}
    project={}
    ref=reports["quickjs"]
    for vm,d in reports.items():
        check(d["js_worker"]==VM[vm],f"{name}: wrong worker in {vm} report")
        hashes=d.get("sha256",{})
        check(hashes.get("lilt",d.get("version"))==ids["lilt"] and
              hashes.get("lilt-js",d.get("worker"))==ids[vm], f"{name}: worker digest")
        check(d.get("revision")==ref.get("revision") and d.get("chrome")==ref.get("chrome"),
              f"{name}: changed fixture revision or comparison browser")
        for mon in d.get("resources",{}).values():
            check(not mon.get("flags") and mon.get("samples",0)>0,f"{name}: monitor flags")
        r,passed,controls=cases(name,d)
        check(len(r)==total and len({v[0] for v in r})==total,f"{name}: wrong original case set")
        records[vm]={v[0]:v for v in r}
        project[vm]=controls
        summary[vm]=sum(map(passed,r))
        summary[vm+"_outcomes"]=dict(Counter(v[1] for v in r))
        if name not in ("dom","dynamic","modules"):
            check(summary[vm]==d["overall"]["strict"].get("pass",0),f"{name}: grading discrepancy")
    a,b=records.values()
    check(a.keys()==b.keys(),f"{name}: mismatched case IDs")
    if name not in ("dynamic","modules"):
        check(all(a[k][3:5]==b[k][3:5] for k in a),f"{name}: inconsistent Chrome results")
        summary["chrome_raw"]=sum(v[3]==0 for v in a.values())
    summary["revision"]=ref.get("revision")
    summary["chrome"]=ref.get("chrome")
    summary["ordered_case_sha256"]=digest(list(a))
    summary["result_sha256"]={k:digest(list(v.values())) for k,v in records.items()}
    summary["differences"]=[dict(id=k,quickjs=a[k][1:],v8=b[k][1:]) for k in a if a[k]!=b[k]]
    summary["auxiliary_checks"]=len(project["quickjs"] or [])
    summary["auxiliary_equal"]=project["quickjs"]==project["v8"]
    return summary


def run(name,vm,base,jobs):
    where=base/vm
    where.mkdir(exist_ok=True)
    profile=where/"config"
    (profile/"lilt").mkdir(parents=True,exist_ok=True)
    (profile/"lilt/js-engine").write_text(vm)
    env=dict(os.environ,XDG_CONFIG_HOME=str(profile),SDL_AUDIODRIVER="dummy",NO_AT_BRIDGE="1")
    env.pop("DISPLAY",None);env.pop("WAYLAND_DISPLAY",None)
    check(subprocess.check_output([PROGRAM,"--js-worker"],env=env).decode().strip()==VM[vm],vm)
    target=where/(name+".json")
    folder=ROOT/"tools"/(name if name=="dynamic" else "wpt-"+name)
    work=folder/".work"
    previous=set(work.glob("*/report.json"))
    command=["/usr/bin/python3","-B",str(folder/"run.py")]
    if name=="dynamic":command.append("lilt")
    if name=="dom":command+=["--report",str(target)]
    command+=["--jobs",str(jobs)]
    monitor=base.name+"-"+vm+"-"+name
    subprocess.run(["/usr/bin/python3","tests/monitor.py",monitor,*command],
                   check=True,env=env,timeout=105)
    resource=json.loads((ROOT/"tmp"/(monitor+".json")).read_text())
    check(not resource.get("flags") and resource["exit_code"]==0,"monitored job failed: "+monitor)
    if name=="dynamic":target.write_bytes((work/"lilt.json").read_bytes())
    elif name!="dom":
        fresh=set(work.glob("*/report.json"))-previous
        check(len(fresh)==1,f"{name}: ambiguous output")
        target.write_bytes(fresh.pop().read_bytes())
    return json.loads(target.read_text())


def main():
    ap=argparse.ArgumentParser()
    ap.add_argument("--jobs",type=int,default=5,choices=range(4,9))
    args=ap.parse_args()
    check(Path.cwd()==ROOT,"run from repository root")
    begin=time.monotonic()
    base=Path(tempfile.mkdtemp(prefix="vm-pair-",dir=ROOT/"tmp")).resolve()
    print("Comparison:",base.name,flush=True)
    files={"lilt":PROGRAM,**{k:PROGRAM.with_name(v) for k,v in VM.items()}}
    ids={k:sha(p) for k,p in files.items()}
    report=dict(sha256=ids,cohorts={},note="Selected strict assertions by ID; dynamic is a local reftest and modules are project-authored. No combined WPT rate.")
    bad=[]
    for name in SIZES:
        pair={vm:run(name,vm,base,args.jobs) for vm in VM}
        result=compare(name,pair,ids)
        report["cohorts"][name]=result
        if result["differences"] or not result["auxiliary_equal"]:bad.append(name)
        print(name,result["quickjs"],result["v8"],result["total"],"differences",len(result["differences"]),flush=True)
        (base/"summary.json").write_text(json.dumps(report,indent=2)+"\n")
    check(ids=={k:sha(p) for k,p in files.items()},"browser or worker changed")
    report.update(finished_utc=datetime.now(timezone.utc).isoformat(),elapsed_s=round(time.monotonic()-begin,3),different=bad)
    (base/"summary.json").write_text(json.dumps(report,indent=2)+"\n")
    check(not bad,"VM discrepancies: "+str(bad))


if __name__=="__main__":main()
