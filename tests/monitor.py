#!/usr/bin/python3
"""Run one private test or build with resource accounting on Linux.

One-second tree samples, host/disk baseline + final, and exit accounting for
short processes. Does not inspect other jobs or modify machine-wide settings.
"""
import argparse
import json
import os
import re
import resource
import signal
import statistics
import subprocess
import sys
import time
from pathlib import Path

import psutil

MIB = 1024**2
CPU_COUNT = psutil.cpu_count() or 1
parser = argparse.ArgumentParser()
parser.add_argument("name")
parser.add_argument("cmd", nargs=argparse.REMAINDER)
a = parser.parse_args()
if not re.fullmatch("[a-zA-Z0-9_-]{1,48}", a.name) or not a.cmd:
    parser.error("Use a short name and command")
Path("tmp").mkdir(exist_ok=True)
log, output = (Path("tmp") / (a.name + suffix) for suffix in (".out", ".json"))
events = []
samples = []


def mark(message):
    if message not in events:
        events.append(message)
        print(f"{a.name}: {message}", flush=True)


def artifacts():
    # Count precisely the same roots and regular (not symlink) entries,
    # baseline & final. A long absolute lookup per stat was taking ~1.35 s
    # each pass on 190k artifacts. Keep directory descriptors bounded by
    # depth so stat/open use short, relative paths and refuse symlink hops.
    flags=os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW
    total = count = omitted = 0

    def visit(name, parent=None, depth=0):
        nonlocal total, count, omitted
        if depth>96:
            omitted+=1
            return
        try:
            fd=os.open(name,flags,dir_fd=parent)
        except (FileNotFoundError,NotADirectoryError):
            return
        except OSError:
            omitted+=1
            return
        try:
            with os.scandir(fd) as entries:
                for f in entries:
                    try:
                        if f.is_dir(follow_symlinks=False):
                            visit(f.name,fd,depth+1)
                        elif f.is_file(follow_symlinks=False):
                            total += f.stat(follow_symlinks=False).st_size
                            count += 1
                    except OSError:
                        omitted += 1
        except OSError:
            omitted += 1
        finally:
            os.close(fd)

    for path in [Path("tmp"),Path("build"),*Path("tools").glob("*/.work")]:
        visit(path)
    return dict(bytes=total, files=count, unreadable=omitted)


def host():
    return dict(epoch_utc=time.time(), available_MiB=round(psutil.virtual_memory().available/MIB, 1),
                disk_free_MiB=round(psutil.disk_usage(".").free/MIB, 2),
                temp_free_MiB=round(psutil.disk_usage("/tmp").free/MIB, 2))


def abort_reason(row):
    if min(row["disk_free_MiB"], row["temp_free_MiB"]) < 512:
        return "Insufficient free space (<512 MiB)"
    if row["available_MiB"] < 384:
        return "Insufficient available host RAM (<384 MiB)"
    if row.get("pss_MiB", 0) > 4096:
        return "Process tree PSS exceeded 4 GiB"
    if row.get("write_delta_MiB", 0) > 2048:
        return "Observed job writes exceeded 2 GiB"
    if row.get("write_total_MiB", 0) > 4096:
        return "Observed cumulative job writes exceeded 4 GiB"
    return None


def stop(proc):
    if proc.poll() is None:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
            proc.wait(timeout=3)
        except ProcessLookupError:
            pass
        except subprocess.TimeoutExpired:
            if proc.poll() is None:
                try:
                    os.killpg(proc.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass


def tree_sample(root, previous):
    current = {}
    rss = pss = io = 0
    used = inaccessible = no_io = 0
    try:
        processes = [root] + root.children(recursive=True)
    except psutil.Error:
        processes = []
    for task in processes:
        try:
            ident = (task.pid, task.create_time())
            times = task.cpu_times()
            cpu = times.user + times.system
            rss += task.memory_info().rss
            try:
                pss += task.memory_full_info().pss
            except (psutil.Error, AttributeError):
                inaccessible += 1
            try:
                writes = task.io_counters().write_bytes
            except (psutil.Error, AttributeError):
                writes = 0
                no_io += 1
            old_cpu, old_io = previous.get(ident, (0, 0))
            used += max(0, cpu-old_cpu)
            io += max(0, writes-old_io)
            current[ident] = (cpu, writes)
        except psutil.Error:
            pass
    return (current, used, dict(alive=len(current), rss_MiB=round(rss/MIB, 2),
                               pss_MiB=round(pss/MIB, 2), pss_unavailable=inaccessible,
                               write_delta_MiB=round(io/MIB, 4), writes_unavailable=no_io))


def lower_priority(tree):
    for (pid, created) in tree:
        try:
            task = psutil.Process(pid)
            if task.create_time() == created and task.nice() < 15:
                task.nice(15)
        except psutil.Error:
            continue


before = artifacts()
baseline = host()
psutil.cpu_times_percent(interval=None)
reason = abort_reason(baseline)
start = time.monotonic()
last = start
previous = {}
writes = 0
reduced = False
if reason:
    mark("Blocked before start: "+reason)
    rc = 125
else:
    with log.open("w") as fp:
        proc = subprocess.Popen(a.cmd, stdout=fp, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            root = psutil.Process(proc.pid)
            while proc.poll() is None:
                previous, used, row = tree_sample(root, previous)
                row.update(host())
                stamp = time.monotonic()
                interval, wall = stamp-last, stamp-start
                times = psutil.cpu_times_percent(interval=None)
                writes += row["write_delta_MiB"]
                row.update(seconds=round(wall, 3), write_total_MiB=round(writes, 3),
                           cpu_percent=round(100*used/interval, 1) if interval > .1 else None,
                           host_idle_percent=times.idle if interval > .1 else None,
                           host_wait_percent=getattr(times, "iowait", None) if interval > .1 else None)
                samples.append(row)
                last = stamp
                recent = samples[-10:]
                if len(recent) == 10:
                    if all(x["host_idle_percent"] is not None and x["host_idle_percent"] < 4 for x in recent):
                        avg = statistics.mean(x["cpu_percent"] or 0 for x in recent)
                        if avg < 60*CPU_COUNT:
                            mark("Host CPU saturated for 10 s; other workloads dominate")
                        else:
                            mark("Sustained job saturation for 10 s")
                    if all((x["host_wait_percent"] or 0) > 20 for x in recent):
                        mark("High host I/O wait for 10 s")
                    if row["pss_MiB"]-recent[0]["pss_MiB"] > 384 and all(
                            y["pss_MiB"] > x["pss_MiB"]+5 for x,y in zip(recent,recent[1:])):
                        reason = "Sustained tree PSS increase (>384 MiB in 10 s)"
                    if row["write_total_MiB"]-recent[0]["write_total_MiB"] > 512:
                        mark("High write volume (>512 MiB in 10 s)")
                if wall > 300:
                    mark("Over five minutes; investigate before repeating")
                if row["available_MiB"] < 1024 or min(row["disk_free_MiB"], row["temp_free_MiB"]) < 2048:
                    mark("Low host memory or disk headroom")
                reason = reason or abort_reason(row)
                if reason:
                    mark("Stopped private job: "+reason)
                    stop(proc)
                    break
                if events and not reduced:
                    lower_priority(previous)
                    reduced = True
                try:
                    proc.wait(timeout=max(.01, len(samples)-(time.monotonic()-start)))
                except subprocess.TimeoutExpired:
                    pass
            rc = proc.wait()
        except BaseException:
            stop(proc)
            raise
elapsed = time.monotonic()-start
stats = resource.getrusage(resource.RUSAGE_CHILDREN)
final = host()
after = artifacts()
growth = (after["bytes"]-before["bytes"])/MIB
if growth > 512:
    mark("Project artifact growth over 512 MiB; investigate")
if abort_reason(final):
    mark("Final: "+abort_reason(final))
cpu = stats.ru_utime+stats.ru_stime
summary = {}
for key in ("cpu_percent","rss_MiB","pss_MiB","write_delta_MiB","disk_free_MiB","host_idle_percent"):
    vals = [x[key] for x in samples if x[key] is not None]
    summary[key] = dict(median=round(statistics.median(vals), 3), peak=max(vals), low=min(vals)) if vals else None
peak = max((x["pss_MiB"] for x in samples), default=0)
native_writes = round(stats.ru_oublock*512/MIB, 3) if sys.platform.startswith("linux") else None
result = dict(name=a.name, wall_seconds=round(elapsed, 3), exit_code=rc,
              child_cpu_s=round(cpu, 3), child_mean_percent=round(100*cpu/max(.001,elapsed),1),
              peak_sampled_PSS_MiB=peak, max_individual_RSS_native=stats.ru_maxrss,
              child_block_writes_MiB=native_writes, baseline=baseline, final=final,
              artifacts_before=before, artifacts_after=after, artifacts_delta_MiB=round(growth, 3),
              samples=samples, distribution=summary, flags=events, priority_reduced=reduced,
              notes=("Per-process tree snapshots can miss short jobs. CPU 100%=one logical core. "
                     "Rusage captures CPU, max individual RSS (KiB on Linux) and block writes from exited children. "
                     "PSS unavailable counts are per sample; RSS double-counts shared pages. Host and filesystem "
                     "are shared. Net tmp, build and tools/*/.work file bytes include concurrent tests and logs."))
output.write_text(json.dumps(result,indent=2)+"\n")
print(f"{a.name} exit={rc} wall={elapsed:.3f}s CPU={cpu:.3f}s tree peak PSS={peak:.1f} MiB "
      f"samples={len(samples)} maxRSS={stats.ru_maxrss}KiB free={final['disk_free_MiB']:.0f}MiB "
      f"artifacts={growth:+.2f}MiB writes={native_writes}MiB flags={len(events)}")
if rc or events:
    print("Review",log,output)
sys.exit(125 if reason else rc)
