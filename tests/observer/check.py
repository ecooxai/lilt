#!/usr/bin/python3
"""Exercise one synthetic-only observer per transcript, never a public URL."""
import hashlib
import os
from pathlib import Path
import select
import signal
import struct
import subprocess
import time
from synthetic import examples

BINARY=Path("build/observer/lilt-observer").resolve()
READY=(0x4f425231,1,2*1024*1024,32)
DONE=0x4f424f31
MALFORMED=(1,0,0,0,0,0,0)
UNPINNED=(2,0,0,0,0,0,0)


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


def verify(pid):
    root=Path("/proc")/str(pid)
    status=dict(l.split(":",1) for l in (root/"status").read_text().splitlines() if ":" in l)
    assert status["Seccomp"].strip()=="2" and status["NoNewPrivs"].strip()=="1"
    assert status["Threads"].strip()=="1" and int(status["CapEff"],16)==0
    assert not (root/"environ").read_bytes()
    pipes={e.name:os.readlink(e) for e in (root/"fd").iterdir()}
    assert set(pipes)=={"0","1"} and all(x.startswith("pipe:[") for x in pipes.values())
    assert pipes["0"]!=pipes["1"]
    limits=(root/"limits").read_text().splitlines()
    for key,value in (("Max cpu time",2),("Max open files",2),("Max file size",0),
                      ("Max core file size",0),("Max address space",268435456)):
        line=next(t for t in limits if t.startswith(key))
        assert [int(x) for x in line[len(key):].split()[:2]]==[value,value]


def check(name,blob,expected):
    started=time.monotonic()
    deadline=started+4.5
    p=subprocess.Popen([str(BINARY)],env={},cwd="/",close_fds=True,stdin=subprocess.PIPE,
                       stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
    try:
        hello=take(p,16,deadline)
        assert len(hello)==16 and struct.unpack("=4I",hello)==READY,(name,"no ready",p.poll())
        verify(p.pid)
        assert p.poll() is None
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
            assert not raw and rc==-(signal.SIGTERM if name=="cancel" else signal.SIGALRM),(name,rc,len(raw))
            if name=="watchdog":
                assert 2.5<time.monotonic()-started<4.5
        else:
            assert rc==0 and len(raw)==32,(name,"invalid result",rc,len(raw))
            answer=struct.unpack("=8I",raw)
            assert answer==(DONE,*expected),(name,answer[1:],expected)
        assert not (Path("/proc")/str(p.pid)).exists()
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
    digest=hashlib.sha256(BINARY.read_bytes()).hexdigest()
    failures=[]
    for name,(blob,expected) in cases.items():
        try:
            check(name,blob,expected)
        except Exception as err:
            failures.append((name,str(err)[:200]))
    if failures:
        raise AssertionError(failures[:6])
    assert hashlib.sha256(BINARY.read_bytes()).hexdigest()==digest
    print(f"PASS {len(cases)} isolated observers, fresh PID and containment checked before each payload")
    print("Synthetic only, 16-byte ready plus 32-byte fixed aggregate, no page strings")
    print("Binary SHA-256",digest)


if __name__=="__main__":
    main()
