#!/usr/bin/python3
"""Exercise one synthetic-only observer per transcript, never a public URL."""
import hashlib
import os
from pathlib import Path
import select
import signal
import stat
import struct
import subprocess
import time
from synthetic import examples

BINARY=Path("build/observer/lilt-observer").resolve()
READY=(0x4f425231,1,2*1024*1024,32)
DONE=0x4f424f31
MALFORMED=(1,0,0,0,0,0,0)
UNPINNED=(2,0,0,0,0,0,0)


def require(condition, reason="observer check failed"):
    if not condition:
        raise RuntimeError(reason)


def executable_id(binary):
    metadata=binary.stat()
    require(stat.S_ISREG(metadata.st_mode) and metadata.st_uid in (os.geteuid(),0) and
            not metadata.st_mode & (stat.S_IWGRP|stat.S_IWOTH|stat.S_ISUID|stat.S_ISGID),
            "observer executable metadata")
    return hashlib.sha256(binary.read_bytes()).hexdigest()


def take(p,size,deadline):
    data=bytearray()
    while len(data)<size:
        timeout=max(0,deadline-time.monotonic())
        if not select.select([p.stdout],[],[],timeout)[0]:
            raise TimeoutError("observer response")
        piece=os.read(p.stdout.fileno(),size-len(data))
        if not piece:
            break
        data+=piece
    return data


def verify_v8_layout(status,maps):
    # This opt-in engine reserves large inaccessible regions before confinement.
    # Require an independently checked spendable address budget no larger than
    # the ordinary observer's. Cap writable data separately in the child.
    mib=1024*1024
    for key in ("VmData","VmRSS"):
        kb,unit=status[key].split()
        require(unit=="kB" and 0<int(kb)<=96*1024,"V8 memory measurement: "+key)
    inaccessible=0
    end=0
    for row in maps.splitlines():
        cols=row.split(None,5)
        require(len(cols)>=5,"V8 mapping metadata")
        lo,hi=(int(t,16) for t in cols[0].split("-"))
        require(end<=lo<hi and "wx" not in cols[1],"V8 map permissions or range")
        end=hi
        if len(cols)==5 and cols[1]=="---p" and cols[3]=="00:00" and cols[4]=="0":
            inaccessible+=hi-lo
    require(0<17240*mib-inaccessible<=256*mib,"V8 inaccessible address reservation")


def verify(pid,expected_hash):
    root=Path("/proc")/str(pid)
    running=root/"exe"
    require(os.path.samefile(running,BINARY) and executable_id(running)==expected_hash,
            "observer executable changed")
    status=dict(l.split(":",1) for l in (root/"status").read_text().splitlines() if ":" in l)
    require(status["Seccomp"].strip()=="2" and status["NoNewPrivs"].strip()=="1")
    require(status["Threads"].strip()=="1" and int(status["CapEff"],16)==0)
    require(not (root/"environ").read_bytes())
    pipes={e.name:os.readlink(e) for e in (root/"fd").iterdir()}
    require(set(pipes)=={"0","1"} and all(x.startswith("pipe:[") for x in pipes.values()))
    require(pipes["0"]!=pipes["1"])
    limits=(root/"limits").read_text().splitlines()
    common=(("Max open files",2),("Max file size",0),("Max core file size",0))
    v8_root=Path("build/isolated/v8").resolve()
    if BINARY in (v8_root/"lilt-page",v8_root/"lilt-bundle"):
        verify_v8_layout(status,(root/"maps").read_text())
        expected=common+(("Max cpu time",1),("Max data size",96*1024**2),
                         ("Max address space",17240*1024**2))
    else:
        expected=common+(("Max cpu time",2),("Max address space",268435456))
    for key,value in expected:
        line=next(t for t in limits if t.startswith(key))
        require([int(x) for x in line[len(key):].split()[:2]]==[value,value])


def check(name,blob,expected,expected_hash):
    started=time.monotonic()
    deadline=started+4.5
    p=subprocess.Popen([str(BINARY)],env={},cwd="/",close_fds=True,stdin=subprocess.PIPE,
                       stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    try:
        hello=take(p,16,deadline)
        require(len(hello)==16 and struct.unpack("=4I",hello)==READY,(name,"no ready",p.poll()))
        verify(p.pid,expected_hash)
        require(p.poll() is None)
        remaining=memoryview(blob)
        while remaining:
            if not select.select([],[p.stdin],[],max(0,deadline-time.monotonic()))[1]:
                raise TimeoutError("observer input")
            n=os.write(p.stdin.fileno(),remaining[:select.PIPE_BUF])
            if n<=0:
                raise RuntimeError("short input write")
            remaining=remaining[n:]
        if name=="cancel":
            p.terminate()
        elif name!="watchdog":
            p.stdin.close()
        raw=take(p,33,deadline)
        rc=p.wait(timeout=max(0.05,deadline-time.monotonic()))
        if expected is None:
            require(not raw and rc==-(signal.SIGTERM if name=="cancel" else signal.SIGALRM),(name,rc,len(raw)))
            if name=="watchdog":
                require(2.5<time.monotonic()-started<4.5)
        else:
            require(rc==0 and len(raw)==32,(name,"invalid result",rc,len(raw)))
            answer=struct.unpack("=8I",raw)
            magic,status,seen,staged,missing,denied,faults,markers=answer
            require(magic==DONE and status<=4 and markers<=31 and faults<=96)
            require(seen==staged+missing+denied and seen<=96)
            require(answer==(DONE,*expected),(name,"unexpected result"))
        require(not (Path("/proc")/str(p.pid)).exists())
        print(name,"PASS",len(blob),"B",expected if expected else "terminated",f"{time.monotonic()-started:.3f}s",flush=True)
    finally:
        if p.poll() is None:
            p.kill()
        p.wait(timeout=2)
        p.stdin.close()
        p.stdout.close()


def main():
    cases=examples()
    good=cases["apply"][0]
    cases.update({
        "changed-byte":(good[:-1]+b"!",UNPINNED),
        "changed-metadata":(good.replace(b"lilt.invalid",b"test.invalid"),UNPINNED),
        "trailing":(good+b"!",MALFORMED),
        "truncated":(good[:-19],MALFORMED),
        "oversize":(struct.pack("=4I",0x4f424931,1,READY[2]+1,1),MALFORMED),
        "too-many":(struct.pack("=4I",0x4f424931,1,5,9),MALFORMED),
        "cancel":(good[:20],None),
        "watchdog":(good[:20],None),
        "restart":(good,cases["apply"][1]),
    })
    digest=executable_id(BINARY)
    failures=[]
    for name,(blob,expected) in cases.items():
        try:
            check(name,blob,expected,digest)
        except Exception as err:
            failures.append((name,str(err)[:200]))
    if failures:
        raise AssertionError(failures[:6])
    require(hashlib.sha256(BINARY.read_bytes()).hexdigest()==digest)
    try:
        check("wrong-digest",good,cases["apply"][1],"0"*64)
    except RuntimeError as problem:
        require(str(problem)=="observer executable changed")
    else:
        raise RuntimeError("identity guard did not reject")
    print("Child identity mismatch refused before input")
    print(f"PASS {len(cases)} isolated observers, fresh PID and containment checked before each payload")
    print("Synthetic only, 16-byte ready plus 32-byte fixed aggregate, no page strings")
    print("Binary SHA-256",digest)


if __name__=="__main__":
    main()
