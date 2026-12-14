#!/usr/bin/python3
"""Linux process-start through local static PNG. Requires Pillow and psutil."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import resource
from statistics import median
import subprocess
import tempfile
import time
import threading

from PIL import Image
import psutil

ROOT = Path(__file__).resolve().parent
LILT = ROOT.parent.parent / "build/lilt"
CHROME = os.environ.get("CHROME", "google-chrome")
PAGE = ROOT / "blocks.html"
WORK = ROOT / ".work"


def digest(filename):
    return hashlib.sha256(filename.read_bytes()).hexdigest()


def checked_image(filename):
    with Image.open(filename) as f:
        assert f.size == (800, 600), f.size
        image = f.convert("RGBA")
        assert image.getpixel((100, 10)) == (20, 47, 72, 255)
        assert image.getpixel((100, 50)) == (239, 145, 85, 255)
        assert image.getpixel((100, 115)) == (22, 127, 137, 255)
        assert image.getpixel((640, 115)) == (255, 255, 255, 255)
        return hashlib.sha256(image.tobytes()).hexdigest()


def memory_sample(proc):
    """Only aggregate PSS if every live, observed descendant allowed it."""
    try:
        # Scanning all of /proc via psutil per sample can exceed the
        # lifetime of a short process on a busy 32-core machine.
        if Path(f"/proc/{proc.pid}/task/{proc.pid}/children").is_file():
            members = [proc]
            seen = {proc.pid}
            for parent in members:
                for task in Path(f"/proc/{parent.pid}/task").iterdir():
                    try:
                        children = (task / "children").read_text().split()
                    except (FileNotFoundError, ProcessLookupError):
                        continue
                    for token in children:
                        pid = int(token)
                        if pid not in seen:
                            seen.add(pid)
                            members.append(psutil.Process(pid))
        else:
            members = [proc] + proc.children(recursive=True)
    except (psutil.NoSuchProcess, FileNotFoundError, ProcessLookupError):
        return None
    pss = rss = visible = denied = 0
    for child in members:
        try:
            if child.status() == psutil.STATUS_ZOMBIE:
                continue
            n = child.memory_info().rss
            rss += n
            visible += 1
            rollup = Path(f"/proc/{child.pid}/smaps_rollup")
            if rollup.is_file():
                pss += next(int(line.split()[1])*1024 for line in rollup.read_text().splitlines()
                            if line.startswith("Pss:"))
            else:
                pss += child.memory_full_info().pss
        except (psutil.AccessDenied, PermissionError):
            denied += 1
        except (psutil.NoSuchProcess, ProcessLookupError, FileNotFoundError, StopIteration):
            return None  # Membership changed during sampling.
    if not visible:
        return None
    return dict(observed=visible, denied=denied, rss_bytes=rss, pss_bytes=None if denied else pss)


def measure(exe, stage, trial, trialdir):
    output = trialdir / f"{stage}-{trial}-{exe}.png"
    if exe == "chrome":
        profile = trialdir / f"profile-{stage}-{trial}"
        options = [CHROME, "--headless", "--disable-gpu", f"--user-data-dir={profile}",
                   "--no-first-run", "--no-default-browser-check", "--disable-background-networking",
                   "--disable-sync", "--window-size=800,600", "--force-device-scale-factor=1",
                   f"--screenshot={output}"]
    else:
        options = [str(LILT), "--screenshot", str(output), "--width", "800", "--height", "600"]
    options.append(PAGE.as_uri())
    samples = []
    ready = None
    previous = resource.getrusage(resource.RUSAGE_CHILDREN)
    start = time.perf_counter()
    with subprocess.Popen(options, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as p:
        proc = psutil.Process(p.pid)
        while p.poll() is None:
            elapsed = time.perf_counter() - start
            if ready is None and output.exists() and output.stat().st_size > 0:
                ready = elapsed
            if stage == "memory":
                sample = memory_sample(proc)
                if sample:
                    samples.append(sample)
            if elapsed > 20:
                p.terminate()
                raise TimeoutError(exe)
            time.sleep(0.002 if stage == "memory" else 0.001)
        if p.returncode:
            raise RuntimeError((exe, p.returncode))
    duration = time.perf_counter() - start
    current = resource.getrusage(resource.RUSAGE_CHILDREN)
    result = dict(engine=exe, stage=stage, trial=trial, elapsed_ms=round(duration * 1000, 2),
                  first_nonempty_png_observed_ms=round(1000*(ready or duration), 2),
                  child_cpu_ms=round((current.ru_utime+current.ru_stime-previous.ru_utime-previous.ru_stime)*1000, 2),
                  pixels=checked_image(output))
    if stage == "memory":
        if not samples:
            raise RuntimeError('insufficient sampling time')
        denied = max(x['denied'] for x in samples)
        result.update(samples=len(samples), max_observed_members=max(x['observed'] for x in samples),
                      max_pss_denied=denied,
                      peak_sampled_tree_rss_mib=round(max(x['rss_bytes'] for x in samples)/1048576, 2),
                      peak_sampled_tree_pss_mib=None if denied else round(max(x['pss_bytes'] for x in samples)/1048576, 2))
    return result


def observe(stop, system):
    # One-second host telemetry; does not sample trial processes.
    psutil.cpu_percent()
    t0 = time.monotonic()
    while not stop.wait(1):
        system.append(dict(offset_s=round(time.monotonic()-t0, 2),
                           cpu_percent=psutil.cpu_percent(),
                           available_mib=round(psutil.virtual_memory().available / 1048576)))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pairs",type=int,default=8)
    parser.add_argument("--memory-pairs",type=int,default=4)
    parser.add_argument("--out",type=Path)
    args = parser.parse_args()
    assert args.pairs > 0 and args.memory_pairs > 0
    WORK.mkdir(exist_ok=True)
    chrome = subprocess.check_output([CHROME, "--version"],text=True).strip()
    meta = dict(utc=datetime.now(timezone.utc).isoformat(), chrome=chrome, host=platform.system(),
                arch=platform.machine(), cpu_count=len(os.sched_getaffinity(0)), load_start=os.getloadavg(),
                lilt_sha256=digest(LILT), fixture_sha256=digest(PAGE), viewport=[800,600])
    records = []
    psutil.cpu_percent()
    stop = threading.Event()
    system = []
    observer = threading.Thread(target=observe,args=(stop,system),daemon=True)
    observer.start()
    with tempfile.TemporaryDirectory(prefix="fresh-",dir=WORK) as path:
        for stage, count in (("warmup",1), ("wall",args.pairs), ("memory",args.memory_pairs)):
            for i in range(count):
                pair = ("lilt","chrome") if i%2==0 else ("chrome","lilt")
                for engine in pair:
                    row=measure(engine,stage,i,Path(path))
                    if records and row['pixels'] != records[0]['pixels']:
                        raise RuntimeError('pixel gate failed; timings discarded')
                    records.append(row)
    stop.set()
    observer.join()
    assert meta["lilt_sha256"]==digest(LILT) and meta["fixture_sha256"]==digest(PAGE)
    meta.update(load_end=os.getloadavg(),host_busy_percent=psutil.cpu_percent())
    print('verified',len(records),'images',records[0]['pixels'][:12], 'host busy',meta['host_busy_percent'])
    summaries={}
    for engine in ('lilt','chrome'):
        stats={}
        for field in ['elapsed_ms','first_nonempty_png_observed_ms','child_cpu_ms',
                      'peak_sampled_tree_rss_mib','peak_sampled_tree_pss_mib']:
            stage='memory' if 'peak_' in field else 'wall'
            vals=[x[field] for x in records if x['engine']==engine and x['stage']==stage]
            stats[field]=None if None in vals else round(median(vals),2)
        summaries[engine]=stats
        print(engine,stats)
    data=dict(metadata=meta,host_samples=system,medians=summaries,trials=records)
    target=args.out or WORK/'latest.json'
    target.write_text(json.dumps(data,indent=2)+'\n')


if __name__=="__main__":
    main()

