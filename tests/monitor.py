#!/usr/bin/python3
"""Measure a named test or build, including children, at one-second intervals."""
import argparse,os,subprocess,sys,time,json,resource,psutil,re
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument("name",type=str)
p.add_argument("cmd",nargs=argparse.REMAINDER)
a=p.parse_args()
if not re.fullmatch("[a-zA-Z0-9_-]{1,48}",a.name) or not a.cmd: p.error("Use a short name and command")
cwd=Path("tmp");cwd.mkdir(exist_ok=True)
log=cwd/(a.name+".out");out=cwd/(a.name+".json")
start=time.monotonic();samples=[];previous={};peak=0
with log.open("w") as fp:
    proc=subprocess.Popen(a.cmd,stdout=fp,stderr=subprocess.STDOUT,start_new_session=True)
    try:
        root=psutil.Process(proc.pid)
        while proc.poll() is None:
            rss=pss=used=0;denied=0;current={}
            try:tree=[root]+root.children(recursive=True)
            except psutil.Error:tree=[]
            for task in tree:
                try:
                    ident=(task.pid,task.create_time())
                    times=task.cpu_times()
                    current[ident]=times.user+times.system
                    used+=max(0,current[ident]-previous.get(ident,0))
                    rss+=task.memory_info().rss
                    try:pss+=task.memory_full_info().pss
                    except (psutil.Error,AttributeError):denied+=1
                except psutil.Error:pass
            wall=time.monotonic()-start
            previous=current;peak=max(peak,pss)
            samples.append({"seconds":round(wall,3),"alive":len(current),
                "cpu_percent":round(100*used/max(.01,wall-samples[-1]["seconds"]),1) if samples else None,
                "rss_MiB":round(rss/1048576,2),"pss_MiB":round(pss/1048576,2),"pss_unavailable":denied})
            try:proc.wait(timeout=max(0.01,len(samples)-wall))
            except subprocess.TimeoutExpired:pass
    except KeyboardInterrupt:
        proc.terminate()
        raise
    rc=proc.wait()
elapsed=time.monotonic()-start
stats=resource.getrusage(resource.RUSAGE_CHILDREN)
cpu=stats.ru_utime+stats.ru_stime
result={"name":a.name,"wall_seconds":round(elapsed,3),"exit_code":rc,
        "child_cpu_s":round(cpu,3),"peak_sampled_PSS_MiB":round(peak/1048576,2),
        "max_individual_RSS_native":stats.ru_maxrss,"samples":samples,
        "notes":"Tree observations are approximate lower-bound samples. Short tasks can be missed. RSS double-counts shared pages."}
out.write_text(json.dumps(result,indent=2)+"\n")
print(f"{a.name} exit={rc} wall={elapsed:.3f}s CPU={cpu:.3f}s sampled tree peak PSS={peak/1048576:.1f} MiB samples={len(samples)}")
if rc or elapsed>300:print("Review",log)
sys.exit(rc)
