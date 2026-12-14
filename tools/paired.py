#!/usr/bin/env python3
"""Join completed, same-input browser trials by case ID. Does not execute a browser."""
import argparse
import collections
import datetime
import hashlib
import json
import pathlib
import re

P = pathlib.Path
ROOT = P(__file__).resolve().parent.parent
ORDER = ["both", "chrome_only", "lilt_only", "neither"]
SUMMARY = {}
SHA = {}
FILES = {}
EPOCH = 0


def check(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load(path, current=True):
    if current:
        check(path.stat().st_mtime >= EPOCH, f"stale source: {path.name}")
    data = json.loads(path.read_text())
    FILES[str(path.relative_to(ROOT))] = digest(path)
    return data


def joined(name, count, rows, revision, method):
    # A timed-out attempt is not a pass. Keep timeouts as separately visible
    # subsets of the four disjoint outcome classes, not extra denominators.
    paired = {k: [] for k in ORDER}
    timed_out = {"lilt": [], "chrome": []}
    uncertain = []
    ids = set()
    for key, lilt, chrome, lto, cto, note in rows:
        check(key and key not in ids, f"{name}: duplicate/missing ID {key}")
        ids.add(key)
        check(not (lilt and lto or chrome and cto), f"{name}: passed timeout")
        slot = ("both" if lilt else "chrome_only") if chrome else ("lilt_only" if lilt else "neither")
        paired[slot].append(key)
        if lto:
            timed_out["lilt"].append(key)
        if cto:
            timed_out["chrome"].append(key)
        if note:
            uncertain.append([key, note])
    check(len(ids) == count, f"{name}: expected {count}, got {len(ids)}")
    counts = {k: len(v) for k,v in paired.items()}
    counts.update(lilt_timeout=len(timed_out["lilt"]), chrome_timeout=len(timed_out["chrome"]))
    SUMMARY[name] = dict(total=count, revision=revision, method=method, counts=counts,
                         ids=paired, timeouts=timed_out, qualifications=uncertain)
    print(name, *counts.values())


def newest(suite):
    files = (ROOT / "tools" / suite / ".work").glob("*/report.json")
    result = load(max(files, key=lambda x:x.stat().st_mtime))
    for k,v in result.get("sha256", {}).items():
        if k in SHA:
            check(v == SHA[k], f"{suite}: mismatched {k}")
    for v in result.get("resources", {}).values():
        check(not v.get("flags") and v.get("samples",0)>0, f"{suite}: resource flag")
    return result


def script(name, count, records, revision):
    # Adapter tokens T0/F2 stand for a thrown exception / failed assertion,
    # not a timeout. Whole-run timeouts fail the runner, preventing a report.
    rows = []
    ordinal = collections.Counter()
    for row in records:
        file = row["file"]
        ordinal[file] += 1
        key = f"{file}#{row.get('index',ordinal[file])}: {row['name']}"
        lt, ct = row["lilt_adapter"], row["chrome_adapter"]
        chrome = row.get("chrome_original",row.get("chrome_wpt")) == 0
        lilt = bool(re.fullmatch(r"P[0-9]+", lt or ""))
        check(chrome == bool(re.fullmatch(r"P[0-9]+", ct or "")),
              f"{name} adapter disagreement at {key}")
        strict = row.get("strict",row.get("lilt"))
        details = "" if strict=="pass" else f"chrome={ct}, lilt={lt}, strict={strict}"
        rows.append((key, lilt, chrome, lt=="TIMEOUT", ct=="TIMEOUT", details))
    joined(name, count, rows, revision, "raw return; P0 no assertion; non-strict rows listed")
    SUMMARY[name]["strict_shared"] = sum(r.get("strict",r.get("lilt")) == "pass" for r in records)


def images(suite, count, folder, left, right, rows):
    path = ROOT / "tools" / folder
    work = path / ".work"
    if left is None:
        left = (work / "lilt.latest").read_text().strip() + "/results.json"
    l = load(work / left)
    if right is None:
        right = ".work/" + (work / "chrome.latest").read_text().strip() + "/results.json"
    c = load(path / right, False)
    check(l["revision"] == c["revision"], f"{suite}: fixture revision disagreement")
    check((l.get("version") or l.get("version_or_sha256")) == SHA["lilt"],
          f"{suite}: binary mismatch")
    if suite == "dynamic":
        check(l["worker"] == SHA["lilt-js"], "dynamic worker mismatch")
    lt = {r["test"]:r for r in l[rows]}
    ct = {r["test"]:r for r in c[rows]}
    check(len(lt) == len(l[rows]) and len(ct) == len(c[rows]) and lt.keys() == ct.keys(),
          f"{suite}: different or duplicate case sets")
    matches = []
    for key,v in lt.items():
        other = ct[key]
        check(v["reference"] == other["reference"], key)
        a,b = v["status"], other["status"]
        q = f"chrome={b}, lilt={a}" if {a,b}-{"MATCH","FAIL"} else ""
        matches.append((key,a=="MATCH",b=="MATCH",a=="TIMEOUT",b=="TIMEOUT",q))
    joined(suite,count,matches,l["revision"],
           "nonuniform own-reference pixel match; same-source Chrome 156 baseline"
           + ("; script-on must differ from off" if suite=="dynamic" else ""))
    SUMMARY[suite]["chrome"] = c.get("version") or c.get("version_or_sha256")


def paired_script_cohort(name, count, runtime):
    """Require both explicitly chosen JS workers and same source digests."""
    expected = {k:digest(ROOT / "build" / k) for k in
                ("lilt", "lilt-js", "lilt-js-v8", "lilt-js-v8.required", "lilt-markup", "lilt-raster")}
    folder = ROOT / "tools" / ("wpt-" + name) / ".work"
    by_worker = {}
    for path in folder.glob("*/report.json"):
        if path.stat().st_mtime < EPOCH:
            continue
        result = load(path)
        check(result.get("sha256") == expected, f"{name}: incomplete or changed binary set")
        wk = result["js_worker"]
        check(isinstance(wk,dict) and len(wk)==1, f"{name}: expected a worker fingerprint")
        key = next(iter(wk))
        check(key in ("lilt-js","lilt-js-v8") and expected[key]==wk[key] and key not in by_worker,
              f"{name}: duplicate or inconsistent worker identity")
        check(result.get("resources") and all(
            not v.get("flags") and v.get("samples",0)>0 for v in result["resources"].values()),
              f"{name}: invalid or flagged monitor")
        by_worker[key] = result
    check(len(by_worker)==2, f"{name}: missing comparison worker")
    current = by_worker[runtime]
    for entry in by_worker.values():
        for field in ("revision", "chrome", "tests", "overall"):
            check(current[field]==entry[field], f"{name}: workers diverged at {field}")
    records = [row for row in current["tests"] if row["group"]!="project"]
    script(name,count,records,current["revision"])
    check(SUMMARY[name]["strict_shared"]==current["overall"]["strict"].get("pass",0),
          f"{name}: assertion accounting mismatch")
    SUMMARY[name]["chrome"] = current["chrome"]
    SUMMARY[name]["worker_sha256"] = {k:expected[k] for k in by_worker}
    SUMMARY[name]["project_controls"] = current.get("by_api",{}).get("project")


def main():
    global EPOCH
    ap = argparse.ArgumentParser()
    ap.add_argument("gate",help="Prefix of an already completed series of monitor outputs in tmp/")
    ap.add_argument("out",type=P)
    ap.add_argument("--walk",action="store_true",help="Require the local 61-case traversal comparison from this gate")
    ap.add_argument("--style",action="store_true",help="Compare CSS declarations and computed properties across both workers")
    ap.add_argument("--geometry",action="store_true",help="Require paired synchronous DOMRect and observer controls")
    ap.add_argument("--view",action="store_true",help="Require matched CSSOM View and script-element data for both workers")
    args = ap.parse_args()
    check(re.fullmatch(r"[a-zA-Z0-9_-]+",args.gate), "invalid gate name")
    stem = ROOT / "tmp" / args.gate
    EPOCH = P(f"{stem}-smoke.json").stat().st_mtime
    for job in "build smoke static blink dynamic wide audit flex sync".split():
        result = load(P(f"{stem}-{job}.json"),job not in ("build","smoke"))
        check(not result["exit_code"] and not result["flags"], f"failed or flagged: {job}")
    dynamic = load(ROOT / "tools" / "dynamic" / ".work" / "lilt.json")
    worker = dynamic.get("js_worker", "lilt-js")
    check(worker in ("lilt-js", "lilt-js-v8"), "unexpected worker identity")
    SHA.update({"lilt":digest(ROOT / "build" / "lilt"),
                "lilt-js":digest(ROOT / "build" / worker)})
    print("suite both chrome_only lilt_only neither lilt_timeout chrome_timeout")
    images("static",42,"wpt","lilt.json","results/chrome-156.json","result")
    images("blink",16,"wpt","blink-lilt.json","results/blink-chrome-156.json","result")
    images("dynamic",22,"dynamic","lilt.json","results/chrome.json","rows")
    images("wide",129,"wpt-wide",None,"results/chrome.json","results")
    images("flex",100,"wpt-flex",None,None,"results")
    dom = load(P(f"{stem}-dom.json"))
    check(dom["sha256"]==SHA,"DOM binary mismatch")
    script("dom",123,[dict(row,file=file["path"]) for file in dom["files"]
                      for row in file["tests"]],dom["revision"])
    for suite,n in (("query",98),("utf8",72),("body",69),("stream",66),
                    ("request",183),("abort",40),("media",64),("mutation",65),("custom",45),("template",21),("shadow",42)):
        r = newest("wpt-"+suite)
        # Keep each cohort's project-authored guards outside the WPT total.
        records = [row for row in r["tests"] if row.get("group") != "project"]
        script(suite,n,records,r["revision"])
        check(SUMMARY[suite]["strict_shared"] == r["overall"]["strict"]["pass"],
              f"{suite}: assertion accounting mismatch")
        SUMMARY[suite]["chrome"] = r["chrome"]
    if args.walk:
        r = newest("wpt-walk")
        check(r.get("js_worker") == worker and r["sha256"] == SHA, "traversal worker mismatch")
        script("walk",61,r["tests"],r["revision"])
        check(SUMMARY["walk"]["strict_shared"] == r["overall"]["strict"]["pass"],
              "walk: assertion accounting mismatch")
        SUMMARY["walk"]["chrome"] = r["chrome"]
    if args.style:
        paired_script_cohort("style",62,worker)
    if args.geometry:
        paired_script_cohort("geometry",79,worker)
    if args.view:
        paired_script_cohort("script",35,worker)
        paired_script_cohort("view",50,worker)
    r = newest("wpt-origin")
    for name,sha in r["lilt_sources"].items():
        check(sha==digest(ROOT / name),f"{name}: source mismatch")
    for mode in ("origin","href"):
        joined(mode,70,[(str(row["i"]),row["resolved_"+mode]==row[mode],
                         row["chrome_"+mode]==row[mode],False,False,"")
                        for row in r["rows"]],r["revision"],
               "same URL vectors, C probe vs native Chrome URL")
    report = dict(recorded_utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                  gate=args.gate,js_worker=worker,sha256=SHA,source_digest=FILES,
                  note="Selected samples only. No combined WPT rate. Not page-speed or site proof.",
                  suites=SUMMARY)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open("x") as fp:
        json.dump(report,fp,indent=2,ensure_ascii=True)
        fp.write("\n")


if __name__ == "__main__":
    main()
