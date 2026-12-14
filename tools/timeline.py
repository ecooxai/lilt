#!/usr/bin/python3
"""Render the evidence index from reviewed Git milestones and exact UTC test records."""
import subprocess, json, hashlib
from datetime import datetime,timezone
from zoneinfo import ZoneInfo
from pathlib import Path
root=Path(__file__).resolve().parents[1]
folder=root/"evidence"
base=datetime.fromisoformat("2026-12-14T09:02:07+00:00")
zone=ZoneInfo("America/Los_Angeles")
def git(*args):
    return subprocess.check_output(["git",*args],text=True,cwd=root).strip()
def clock(t):
    dt=int((t-base).total_seconds())
    return {"utc":t.astimezone(timezone.utc).strftime("%Y-%m-%d %H:%M:%S UTC"),
       "pacific":t.astimezone(zone).strftime("%Y-%m-%d %H:%M:%S %Z"),
       "elapsed_seconds":dt,"elapsed":"%02d:%02d:%02d"%(dt//3600,(dt%3600)//60,dt%60)}
def file_digest(filename):
    path=folder/filename
    return hashlib.sha256(path.read_bytes()).hexdigest()
items=[]
allrows=json.loads((folder/"checkpoints.json").read_text())
for short,score,title,source in allrows:
    commit,ts=git("show","-s","--format=%H %cI",short).split()
    stamp=datetime.fromisoformat(ts.replace('Z','+00:00'))
    items.append(dict(commit=commit,score=score,title=title,proof=source,time_source="Git commit time",**clock(stamp)))
items.sort(key=lambda i:i["elapsed_seconds"])
visuals=json.loads((folder/"visuals.json").read_text())
for img in visuals:
    img.update(clock(datetime.fromisoformat(img["captured"])),sha256=file_digest(img["file"]))
site=json.loads((folder/"firsts.json").read_text())
for key,event in site.items():
    if event["status"]=="pending":continue
    if event["status"]!="verified" or len(event["frames"])!=3 or not event["conditions"]:raise ValueError(key)
    if git("rev-parse",event["commit"])!=event["commit"]:raise ValueError(key)
    if len(set(file_digest(f) for f in event["frames"]))!=3:raise ValueError("duplicate frames")
    event.update(clock(datetime.fromisoformat(event["verified_at"])))
log=["# Lilt · development evidence","","Started **2026-12-14 09:02:07 UTC · 01:02:07 PST**. Elapsed columns are hh:mm:ss since the request.",
    "This is an engineering record, not a finished browser. Ratings are subjective estimates against a daily Chromium browser at 100. Earlier scores are reconstructed conservatively from verified capabilities, not original test measurements.",
    "","## First verified site milestones","",
    "Only a successful interaction qualifies. A page title, status code, shell, local file or synthetic simulation does not count. Failed trials stay out of this gallery.",""]
for key,event in site.items():
    log.append("### "+key+" · "+event["status"])
    log+=["",event["criterion"],""]
    if event["status"]=="verified":
        log += [f'{event["utc"]} · {event["pacific"]} · +{event["elapsed"]} · {event["commit"]}',event["conditions"],
              " · ".join(f"[Frame {i+1}]({p})" for i,p in enumerate(event["frames"])),""]
log+=["## Engineering checkpoints","","Timestamps are exact Git commit records, not claims about first frame or exact test finish. Reports retain their own run times.",
    "","| UTC | Pacific | Elapsed | Commit | Estimate | Checkpoint and proof |","|---|---|---|---|---|---|"]
for i in items:
    log.append(f'| {i["utc"][:-4]} | {i["pacific"][:-4]} | {i["elapsed"]} | {i["commit"][:8]} | {i["score"]}/100 | **{i["title"]}**. {i["proof"]} |')
log+=["","## Original safe visuals","","Approximate capture times for archived images are original file modification times. The named commit is the related feature checkpoint, not a claim that the exact committed binary made a pre-commit capture. Reproductions, if any, are identified separately.",""]
for v in visuals:
    log.append(f'- [{v["title"]}]({v["file"]}) · {v["description"]} · {v["utc"]} / {v["pacific"]} · +{v["elapsed"]} · related {v["checkpoint"]}')
log+=["","Full hashes, UTC timestamps and proofs: [timeline.json](timeline.json). Refresh after review with `/usr/bin/python3 tools/timeline.py`.",""]
(folder/"index.md").write_text("\n".join(log))
(folder/"timeline.json").write_text(json.dumps({"requested_at":base.isoformat(),"milestones":items,"visuals":visuals,"firsts":site},indent=2,ensure_ascii=False)+"\n")
